// SPDX-License-Identifier: MIT
//
// Stardew Valley's light, drawn in one step with the way to the panel.
//
// The port draws the game's world larger than a small panel: 1366 x 1025 for
// one of 640 x 480. The game then lays full-size layers over that world: the
// light of the lamps and the night, in rain an orange and a blue tint, at
// times a fade. Each layer costs the GPU all 1.4 million points again.
//
// The layers change colours only, so they can wait until the world goes to the
// panel. There one pixel program reads the world's four points for each point
// of the panel, does the layers' sums on each as the GPU's blending did, and
// mixes the four as its filter did. When the game draws anything else on the
// world after a layer, the layers that wait are laid first, the game's own
// way, so the order never changes. README.md has what was measured.
//
// No file of the game or the port changes. The port's MonoGame loads the patch
// its MONOGAME_PATCH names; stardewvalley.txt names this one there, which
// first loads the port's own. In every case below it does nothing, and the
// game is the one it was before:
//
//   - another game or another MonoGame than the ones it was tried with (their
//     files' own ids), or a game with mods (SMAPI, or any other patch on the
//     three methods it follows);
//   - another GPU than the Mali-G31 or another panel than 640 x 480, the only
//     ones it was measured on. Its program costs more on a larger panel;
//   - a small picture, drawn both ways before the first use, that is not the
//     same both ways;
//   - a program that the GPU's driver refuses, or an error at any time: off
//     until the game ends;
//   - a last start that ended within the first frames of one of its programs
//     (Mark).
using System;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using HarmonyLib;
using Microsoft.Xna.Framework;
using Microsoft.Xna.Framework.Graphics;

public class ModEntryPointAttribute : Attribute { }

[ModEntryPoint]
public static class StardewLight {
	const string Id = "zyperos.stardew-light";
	// Stardew Valley 1.6.15.24356, and the MonoGame of the port
	const string Game = "6ddc2191-c9e7-47d6-9866-b1353ceabb4c", MonoGame = "07168112-7b51-4b39-9526-2f4958eeba6f";
	const string Gpu = "Mali-G31";
	const int PanelWidth = 640, PanelHeight = 480;
	const int Safe = 120;      // frames on the panel since a program's first use before it counts as a good one

	const BindingFlags All = BindingFlags.Static | BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;

	public static bool on = true;           // the switch of our own tests, which draw a moment both ways
	public static int laid, late, plain;    // frames: layers drawn with the world, laid the game's way after all, none
	static bool used, proved;               // used: no more once anything is not as it was tried
	static readonly int[] since = new int[2];      // frames since the first use of the dry program and of the wet one, 0 before it

	// The game's and MonoGame's own fields
	static Type game1, plainHooks;
	static MethodInfo drawLight, toPanel, batchEnd, gpuName;
	static FieldInfo hooks, screenshot, lightBlend, lightRect, staminaRect, fadeRect, outdoors;
	static PropertyInfo netBool, quality, zoom;
	static MethodInfo raining, split, unscaled;
	static Func<object> lightmap, location, options;
	static FieldInfo batcher, batchEffect, batchBlend, batchSort, targets, itemCount, items;
	static FieldInfo itemTexture, topLeft, topRight, bottomLeft, bottomRight;

	// The layers of this frame that wait
	class Layers {
		public Texture2D Light;
		public BlendState Blend;
		public float Scale;
		public bool Rain, Tinted;
		public Vector4 Tint;
	}
	static Layers waiting;
	static RenderTarget2D world;
	static int stage;        // 0 the world is drawn, 1 it goes to the panel, 2 it went
	static bool mine;        // a batch of ours
	static SpriteBatch batch;

	public static void Main() {
		string port = Environment.GetEnvironmentVariable("ZYPEROS_PORT_PATCH");      // the port's own patch first, as MonoGame loads it
		if (!string.IsNullOrEmpty(port))
			foreach (Type t in Assembly.LoadFrom(port).GetTypes())
				if (t.GetCustomAttributes(false).Any(a => a.GetType().Name == "ModEntryPointAttribute")) t.GetMethod("Main").Invoke(null, null);
		var harmony = new Harmony(Id);
		try {
			string no = Start(harmony);
			if (no == null) { used = true; Say("ready"); } else Say("not used: " + no);
		} catch (Exception e) {
			try { harmony.UnpatchAll(Id); } catch { }
			Say("not used: " + e);
		}
	}
	static void Say(string s) { Console.WriteLine("ZyperOS, the light: " + s); }
	static void Off(string why) { if (used) Say("off: " + why); used = false; waiting = null; Mark.Good(0, 1, 2); }

	// What it follows, found by name. null, or why it is not used
	static string Start(Harmony harmony) {
		var all = AppDomain.CurrentDomain.GetAssemblies();
		if (all.Any(a => a.GetName().Name == "StardewModdingAPI")) return "a game with mods";
		var game = all.FirstOrDefault(a => a.GetType("StardewValley.Game1", false) != null);
		if (game == null || game.ManifestModule.ModuleVersionId.ToString() != Game) return "another version of the game";
		if (typeof(SpriteBatch).Assembly.ManifestModule.ModuleVersionId.ToString() != MonoGame) return "another version of the port";
		if (!Mark.Allowed()) return "the last start ended in its first frames";

		game1 = game.GetType("StardewValley.Game1", true); plainHooks = game.GetType("StardewValley.Mods.ModHooks", true);
		hooks = Field(game1, "hooks"); screenshot = Field(game1, "takingMapScreenshot"); lightBlend = Field(game1, "lightingBlend");
		lightRect = Field(game1, "lightingRect"); staminaRect = Field(game1, "staminaRect"); fadeRect = Field(game1, "fadeToBlackRect");
		lightmap = Getter("lightmap"); location = Getter("currentLocation"); options = Getter("options");
		unscaled = Property(game1, "useUnscaledLighting").GetGetMethod(true);
		Type place = location.Method.ReturnType, choices = options.Method.ReturnType;
		outdoors = Field(place, "isOutdoors"); raining = Method(place, "IsRainingHere"); netBool = Property(outdoors.FieldType, "Value");
		quality = Property(choices, "lightingQuality"); zoom = Property(choices, "zoomLevel");
		split = Method(game.GetType("StardewValley.LocalMultiplayer", true), "IsLocalMultiplayer");

		Type sb = typeof(SpriteBatch);
		batcher = Field(sb, "_batcher"); batchEffect = Field(sb, "_effect"); batchBlend = Field(sb, "_blendState"); batchSort = Field(sb, "_sortMode");
		gpuName = Method(Found(sb.Assembly.GetType("OpenGL.GL", false), sb, "OpenGL.GL"), "GetString");
		targets = Field(typeof(GraphicsDevice), "_currentRenderTargetBindings");
		itemCount = Field(batcher.FieldType, "_batchItemCount"); items = Field(batcher.FieldType, "_batchItemList");
		Type item = items.FieldType.GetElementType();
		itemTexture = Field(item, "Texture"); topLeft = Field(item, "vertexTL"); topRight = Field(item, "vertexTR");
		bottomLeft = Field(item, "vertexBL"); bottomRight = Field(item, "vertexBR");

		drawLight = Method(game1, "DrawLightmapOnScreen"); toPanel = Method(game1, "renderScreenBuffer"); batchEnd = Method(sb, "End");
		harmony.Patch(drawLight, Ours("LightPrefix")); harmony.Patch(toPanel, Ours("PanelPrefix"), Ours("PanelPostfix")); harmony.Patch(batchEnd, Ours("EndPrefix"));
		return null;
	}
	static T Found<T>(T x, Type t, string n) where T : class { if (x == null) throw new Exception("no " + n + " in " + t); return x; }
	static FieldInfo Field(Type t, string n) { return Found(t.GetField(n, All), t, n); }
	static PropertyInfo Property(Type t, string n) { return Found(t.GetProperty(n, All), t, n); }
	static MethodInfo Method(Type t, string n) { return Found(t.GetMethod(n, All), t, n); }
	static Func<object> Getter(string n) { return (Func<object>)Delegate.CreateDelegate(typeof(Func<object>), Property(game1, n).GetGetMethod(true)); }
	static HarmonyMethod Ours(string n) { return new HarmonyMethod(typeof(StardewLight).GetMethod(n, All)); }

	// What can only be known once the game draws. null, or why it is not used
	static string Here(GraphicsDevice gd) {
		string name = (string)gpuName.Invoke(null, new[] { Enum.ToObject(gpuName.GetParameters()[0].ParameterType, 0x1F01) }) ?? "";      // GL_RENDERER
		if (!name.Contains(Gpu)) return "another GPU, " + name;
		var p = gd.PresentationParameters;
		if (p.BackBufferWidth != PanelWidth || p.BackBufferHeight != PanelHeight) return "another panel, " + p.BackBufferWidth + " x " + p.BackBufferHeight;
		foreach (MethodBase m in new MethodBase[] { drawLight, toPanel, batchEnd }) {
			var of = Harmony.GetPatchInfo(m); string other = of == null ? null : of.Owners.FirstOrDefault(o => o != Id);
			if (other != null) return "another patch on " + m.Name + ", " + other;
		}
		return null;
	}

	// The game is about to lay the light on the world. false: it does not, and the layers wait
	static bool LightPrefix(object __instance, RenderTarget2D target_screen) {
		if (!used || !on) return true;
		try {
			if (stage != 0 || target_screen == null || (bool)screenshot.GetValue(__instance) || hooks.GetValue(null).GetType() != plainHooks || (bool)split.Invoke(null, new object[] { false })) return true;
			var gd = target_screen.GraphicsDevice;
			if (!OnWorld(gd, target_screen)) return true;
			if (!proved) { string no = Here(gd); if (no != null) Off(no); else world = target_screen; return true; }

			object place = location(), choices = options();
			bool rain = (bool)netBool.GetValue(outdoors.GetValue(place), null) && (bool)raining.Invoke(place, null);
			// A layer over the world took an R36S 2.9 ms for a million points, this program 10.7 for a million of the panel
			if ((rain ? 3 : 1) * target_screen.Width * target_screen.Height < 4 * PanelWidth * PanelHeight) return true;
			if (waiting != null && world == target_screen) Lay(waiting, world);
			var v = gd.Viewport; v.Bounds = target_screen.Bounds; gd.Viewport = v;      // as the game's own method leaves it
			world = target_screen;
			float scale = (int)quality.GetValue(choices, null) / 2;
			if ((bool)unscaled.Invoke(__instance, null)) scale /= (float)zoom.GetValue(choices, null);
			waiting = new Layers { Light = (Texture2D)lightmap(), Blend = (BlendState)lightBlend.GetValue(__instance), Scale = scale, Rain = rain };
			return false;
		} catch (Exception e) { Off(e.ToString()); return true; }
	}
	static bool OnWorld(GraphicsDevice gd, RenderTarget2D t) { return gd.RenderTargetCount == 1 && ((RenderTargetBinding[])targets.GetValue(gd))[0].RenderTarget == t; }

	// Each batch of sprites that ends while layers wait: a plain colour over the whole world waits too; anything else on the world sends the layers first
	static void EndPrefix(SpriteBatch __instance) {
		if (waiting == null || mine) return;
		try {
			object b = batcher.GetValue(__instance); int n = (int)itemCount.GetValue(b); if (n == 0) return;
			var gd = __instance.GraphicsDevice; object first = ((Array)items.GetValue(b)).GetValue(0); var texture = (Texture2D)itemTexture.GetValue(first);
			if (stage == 1 && n == 1 && gd.RenderTargetCount == 0) {
				if (texture != world) return;
				int k = waiting.Rain ? 1 : 0; if (since[k] == 0) { Mark.Trying(k); since[k] = 1; }
				Effect e = Program(gd, world.Width, world.Height, waiting);
				foreach (var f in new[] { topLeft, topRight, bottomLeft, bottomRight }) { var v = (VertexPositionColorTexture)f.GetValue(first); v.Color = new Color(waiting.Tint); f.SetValue(first, v); }
				e.Parameters["Light"].SetValue(waiting.Light); gd.SamplerStates[1] = SamplerState.LinearClamp; batchEffect.SetValue(__instance, e);
				stage = 2; waiting = null; laid++; return;
			}
			if (stage != 0 || !OnWorld(gd, world)) return;
			if (n == 1 && (SpriteSortMode)batchSort.GetValue(__instance) != SpriteSortMode.Immediate && batchEffect.GetValue(__instance) == null && batchBlend.GetValue(__instance) == BlendState.AlphaBlend &&
				(texture == staminaRect.GetValue(null) || texture == fadeRect.GetValue(null))) {
				var p = (VertexPositionColorTexture)topLeft.GetValue(first); var q = (VertexPositionColorTexture)bottomRight.GetValue(first);
				if (p.Position.X <= 0 && p.Position.Y <= 0 && q.Position.X >= world.Width && q.Position.Y >= world.Height && p.Color.A > 0) {
					Vector4 c = p.Color.ToVector4(); waiting.Tint = c + waiting.Tint * (1 - c.W); waiting.Tinted = true;
					itemTexture.SetValue(first, null); itemCount.SetValue(b, 0); return;
				}
			}
			Layers l = waiting; waiting = null; late++; Lay(l, world);
		} catch (Exception e) { Off(e.ToString()); }
	}

	// The game's own way: each layer over all of the world
	static void Lay(Layers l, RenderTarget2D on) {
		if (batch == null) batch = new SpriteBatch(on.GraphicsDevice);
		mine = true;
		try {
			batch.Begin(SpriteSortMode.Deferred, l.Blend, SamplerState.LinearClamp);
			batch.Draw(l.Light, Vector2.Zero, l.Light.Bounds, Color.White, 0f, Vector2.Zero, l.Scale, SpriteEffects.None, 1f);
			if (l.Rain) batch.Draw((Texture2D)lightRect.GetValue(null), on.Bounds, Color.OrangeRed * 0.45f);
			batch.End();
			if (l.Tinted) { batch.Begin(SpriteSortMode.Deferred, BlendState.AlphaBlend, SamplerState.PointClamp); batch.Draw((Texture2D)staminaRect.GetValue(null), on.Bounds, new Color(l.Tint)); batch.End(); }
		} finally { mine = false; }
	}

	static void PanelPrefix(object __instance) {
		if (!used) return;
		if (!proved && world != null) Prove(__instance);
		stage = waiting != null ? 1 : 0; if (waiting == null) plain++;
	}
	static void PanelPostfix() {
		if (stage == 1 && used) Off("the light was not laid");
		stage = 0; waiting = null;
		for (int k = 0; k < since.Length; k++) if (since[k] > 0 && since[k] <= Safe && ++since[k] > Safe) Mark.Good(k);
	}

	// Before the first use, between two frames' worlds: a small world with light, rain and a tint, drawn both ways. Used only if the GPU draws the same picture
	static void Prove(object game) {
		var gd = world.GraphicsDevice; var before = gd.GetRenderTargets(); var view = gd.Viewport; RenderTarget2D a = null, b = null, c = null; Texture2D picture = null, light = null;
		try {
			Mark.Trying(2);
			const int W = 32, H = 24, PW = 15, PH = 11;
			var px = new Color[W * H]; for (int i = 0; i < px.Length; i++) px[i] = new Color(i * 37 % 256, i * 91 % 256, i * 151 % 256, 255);
			var lx = new Color[8 * 6]; for (int i = 0; i < lx.Length; i++) lx[i] = new Color(40 + i % 8 * 5, 100 - i / 8 * 6, 60 + i % 8 * 3 + i / 8 * 4, 255);      // soft, as the game's light is
			picture = new Texture2D(gd, W, H); picture.SetData(px); light = new Texture2D(gd, 8, 6); light.SetData(lx);
			a = new RenderTarget2D(gd, W, H); b = new RenderTarget2D(gd, PW, PH); c = new RenderTarget2D(gd, PW, PH); if (batch == null) batch = new SpriteBatch(gd);
			int worst = 0;
			foreach (bool rain in new[] { false, true }) {
				var l = new Layers { Light = light, Blend = (BlendState)lightBlend.GetValue(game), Scale = 4, Rain = rain, Tinted = true, Tint = (Color.Blue * 0.2f).ToVector4() };
				gd.SetRenderTarget(a); Put(picture, a.Bounds, SamplerState.PointClamp, null, Color.White); Lay(l, a);
				gd.SetRenderTarget(b); Put(a, b.Bounds, SamplerState.LinearClamp, null, Color.White);
				gd.SetRenderTarget(c); Effect e = Program(gd, W, H, l); e.Parameters["Light"].SetValue(light); gd.SamplerStates[1] = SamplerState.LinearClamp; Put(picture, c.Bounds, SamplerState.LinearClamp, e, new Color(l.Tint));
				gd.SetRenderTarget(null); var p = new Color[PW * PH]; var q = new Color[PW * PH]; b.GetData(p); c.GetData(q);
				for (int i = 0; i < p.Length; i++) worst = Math.Max(worst, Math.Max(Math.Abs(p[i].R - q[i].R), Math.Max(Math.Abs(p[i].G - q[i].G), Math.Abs(p[i].B - q[i].B))));
			}
			if (worst > 3) Off("the small picture differs by " + worst + " of 255"); else { proved = true; Mark.Good(2); Say("on, the small picture differs by " + worst + " of 255"); }
		} catch (Exception e) { Off(e.ToString()); } finally {
			mine = false; foreach (var t in new Texture2D[] { a, b, c, picture, light }) if (t != null) t.Dispose();
			if (before.Length == 0) gd.SetRenderTarget(null); else gd.SetRenderTargets(before); gd.Viewport = view; made = null;
		}
	}
	static void Put(Texture2D t, Rectangle to, SamplerState how, Effect e, Color c) { mine = true; try { batch.Begin(SpriteSortMode.Deferred, BlendState.Opaque, how, null, null, e); batch.Draw(t, to, c); batch.End(); } finally { mine = false; } }

	// The pixel program for a world and a light of these sizes, with them as constants: dry, or with the rain's orange in it
	static Effect dry, wet; static string made; static int count;
	static Effect Program(GraphicsDevice gd, int w, int h, Layers l) {
		string of = w + " " + h + " " + l.Light.Width + " " + l.Light.Height + " " + l.Scale;
		if (made != of) { if (dry != null) { dry.Dispose(); wet.Dispose(); } dry = Make(gd, w, h, l, false); wet = Make(gd, w, h, l, true); made = of; }
		return l.Rain ? wet : dry;
	}
	static string N(double v) { return v.ToString("0.0########", System.Globalization.CultureInfo.InvariantCulture); }
	static Effect Make(GraphicsDevice gd, int w, int h, Layers l, bool rain) {
		Vector4 o = (Color.OrangeRed * 0.45f).ToVector4();
		string text = "uniform sampler2D ps_s0;\nuniform sampler2D ps_s1;\nvarying vec4 vFrontColor;\nvarying vec4 vTexCoord0;\nvoid main()\n{\n" +
			// the four points of the world around this one, and its place between them
			"vec2 p = vTexCoord0.xy * vec2(" + N(w) + ", " + N(h) + ") - 0.5;\nvec2 i = floor(p);\nvec2 f = p - i;\n" +
			"vec2 a = (i + 0.5) * vec2(" + N(1.0 / w) + ", " + N(1.0 / h) + ");\nvec2 b = a + vec2(" + N(1.0 / w) + ", " + N(1.0 / h) + ");\n" +
			// the game's light takes its own square from the world, and so does the rain's orange
			"vec3 l = texture2D(ps_s1, vTexCoord0.xy * vec2(" + N(w / (double)(l.Light.Width * l.Scale)) + ", " + N(h / (double)(l.Light.Height * l.Scale)) + ")).rgb;\n" +
			"l = l * l" + (rain ? " + vec3(" + N(o.X * o.X) + ", " + N(o.Y * o.Y) + ", " + N(o.Z * o.Z) + ")" : "") + ";\n" +
			"vec3 q = max(texture2D(ps_s0, a).rgb - l, 0.0);\nvec3 r = max(texture2D(ps_s0, vec2(b.x, a.y)).rgb - l, 0.0);\n" +
			"vec3 s = max(texture2D(ps_s0, vec2(a.x, b.y)).rgb - l, 0.0);\nvec3 t = max(texture2D(ps_s0, b).rgb - l, 0.0);\n" +
			// the tint comes as the colour of the corners
			"gl_FragColor = vec4(mix(mix(q, r, f.x), mix(s, t, f.x), f.y) * (1.0 - vFrontColor.a) + vFrontColor.rgb, 1.0);\n}\n";
		if (!proved && !Compiles(text)) throw new Exception("the GPU's driver refuses the program");
		byte[] code = Encoding.ASCII.GetBytes(text); var m = new MemoryStream(); var k = new BinaryWriter(m, Encoding.UTF8);
		// MonoGame's own effect file, version 8 for OpenGL: one pixel program with two pictures, one technique, one pass. The corners stay the sprite's own
		k.Write(Encoding.ASCII.GetBytes("MGFX")); k.Write((byte)8); k.Write((byte)0); k.Write(0x5a7e0000 + ++count); k.Write((byte)0);
		k.Write((byte)1); k.Write(false); k.Write(code.Length); k.Write(code); k.Write((byte)2);
		for (int i = 0; i < 2; i++) { k.Write((byte)0); k.Write((byte)i); k.Write((byte)i); k.Write(false); k.Write("ps_s" + i); k.Write((byte)i); }
		k.Write((byte)0); k.Write((byte)0);
		k.Write((byte)2); foreach (string n in new[] { "Texture", "Light" }) { k.Write((byte)3); k.Write((byte)7); k.Write(n); k.Write(""); for (int i = 0; i < 5; i++) k.Write((byte)0); }
		k.Write((byte)1); k.Write("Light"); k.Write((byte)0); k.Write((byte)1); k.Write(""); k.Write((byte)0); k.Write((byte)255); k.Write((byte)0);
		k.Write(false); k.Write(false); k.Write(false); k.Flush();
		return new Effect(gd, m.ToArray());
	}

	// Asked of the driver itself: where a program does not compile, this MonoGame ends the game as it reads the driver's words (a heap error, seen in a try)
	[DllImport("libSDL2-2.0.so.0")] static extern IntPtr SDL_GL_GetProcAddress(string name);
	delegate int CreateShader(int type);
	delegate void ShaderSource(int shader, int count, string[] text, int[] lengths);
	delegate void OnShader(int shader);
	delegate void GetShader(int shader, int what, out int value);
	static T Call<T>(string name) where T : class { IntPtr p = SDL_GL_GetProcAddress(name); if (p == IntPtr.Zero) throw new Exception("no " + name); return (T)(object)Marshal.GetDelegateForFunctionPointer(p, typeof(T)); }
	static bool Compiles(string text) {
		int shader = Call<CreateShader>("glCreateShader")(0x8B30), good; if (shader == 0) return false;      // GL_FRAGMENT_SHADER, GL_COMPILE_STATUS
		Call<ShaderSource>("glShaderSource")(shader, 1, new[] { text }, null); Call<OnShader>("glCompileShader")(shader); Call<GetShader>("glGetShaderiv")(shader, 0x8B81, out good);
		Call<OnShader>("glDeleteShader")(shader); return good == 1;
	}

	// A game that ends with a program's first frames never comes back to say so. A small file does, with one number for each of three: the dry program, the wet one
	// (the first rain may come long after the first light) and the small picture. 0 is good. Written before a first use (1, or 3 after an earlier end) and back to 0
	// after Safe frames. A start that finds 1 goes the game's own way, and the next one tries again (2). After a second end ten starts go without (3 to 12)
	// and the one after them tries (13). Where the file cannot be written, nothing is tried
	static class Mark {
		const int Again = 13;
		static readonly string file = Environment.GetEnvironmentVariable("ZYPEROS_LIGHT_MARK"), self = typeof(StardewLight).Module.ModuleVersionId.ToString();
		static readonly int[] n = new int[3];
		static Exception failed;
		public static bool Allowed() {
			try { var x = File.ReadAllText(file).Split(' '); if (x[0] == self) for (int i = 0; i < n.Length; i++) n[i] = int.Parse(x[i + 1]); } catch { Array.Clear(n, 0, n.Length); }
			bool go = true;
			for (int i = 0; i < n.Length; i++) if (n[i] == 1 || n[i] >= 3 && n[i] < Again) { n[i]++; go = false; }
			if (!go) Write();
			return go;
		}
		public static void Trying(int i) { n[i] = n[i] == 0 ? 1 : 3; Write(); if (failed != null) throw failed; }
		public static void Good(params int[] which) { if (which.All(i => n[i] == 0)) return; foreach (int i in which) n[i] = 0; Write(); }
		static void Write() {
			failed = null; if (string.IsNullOrEmpty(file)) return;
			try {
				if (n.All(x => x == 0)) { File.Delete(file); return; }
				var text = Encoding.ASCII.GetBytes(self + " " + string.Join(" ", n));
				using (var f = new FileStream(file, FileMode.Create)) { f.Write(text, 0, text.Length); f.Flush(true); }      // on the card before the program is used
			} catch (Exception e) { failed = e; }
		}
	}
}
