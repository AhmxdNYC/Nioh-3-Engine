using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Web.Script.Serialization;

namespace Shrine {
    public enum ForgeSound {
        Tab,
        ToggleOn,
        ToggleOff,
        ForgeImport,
        Resolve,
        Launch,
        Warn
    }

    public sealed class ForgePrefs {
        public bool AutoFixLoader = true;
        public bool SoundEnabled = true;
        public bool AutoUpdateOnStartup = true;
        public bool LaunchWithGame = true;
        public bool? AskBeforeGame;  // null: the player never chose
        public bool ShareDiagnosticData = true;
        public bool ReportTipShown;  // "How to report" was closed once (ReportTip)
        public string LastAutoUpdateTag = "";
        public List<string> TurnedOff = new List<string>();  // what "Disable all mods" turned off last: "Enable all mods" brings it back
        public string TurnedOffIn = "";                      // in this game folder

        // A start of the game through Mod Forge (--launch-game) looks for updates first, and asks. On Linux only when the player wants that:
        // the game must not wait for the internet or for an answer. On Windows it goes with the check at the start of Mod Forge.
        public bool AsksBeforeGame { get { return AskBeforeGame ?? (ForgePath.Windows && AutoUpdateOnStartup); } }

        public static string PathFor(string settingsPath) {
            return Path.Combine(CrashGuard.StateDir(settingsPath), "forge-prefs.json");
        }

        public static ForgePrefs Load(string settingsPath) {
            var prefs = new ForgePrefs();
            try {
                string path = PathFor(settingsPath);
                if (!File.Exists(path) || AtomicIo.IsLink(path)) return prefs;
                var ser = new JavaScriptSerializer();
                var dict = ser.DeserializeObject(File.ReadAllText(path, Encoding.UTF8)) as Dictionary<string, object>;
                if (dict == null) return prefs;
                object v;
                if (dict.TryGetValue("autoFixLoader", out v) && v is bool) prefs.AutoFixLoader = (bool)v;
                if (dict.TryGetValue("soundEnabled", out v) && v is bool) prefs.SoundEnabled = (bool)v;
                if (dict.TryGetValue("autoUpdateOnStartup", out v) && v is bool) prefs.AutoUpdateOnStartup = (bool)v;
                if (dict.TryGetValue("launchWithGame", out v) && v is bool) prefs.LaunchWithGame = (bool)v;
                if (dict.TryGetValue("askBeforeGame", out v) && v is bool) prefs.AskBeforeGame = (bool)v;
                if (dict.TryGetValue("shareDiagnosticData", out v) && v is bool) prefs.ShareDiagnosticData = (bool)v;
                if (dict.TryGetValue("reportTipShown", out v) && v is bool) prefs.ReportTipShown = (bool)v;
                if (dict.TryGetValue("turnedOff", out v) && v is object[]) prefs.TurnedOff = ((object[])v).OfType<string>().ToList();
                if (dict.TryGetValue("turnedOffIn", out v) && v is string) prefs.TurnedOffIn = (string)v;
                if (dict.TryGetValue("lastAutoUpdateTag", out v) && v is string) prefs.LastAutoUpdateTag = (string)v;
            } catch { }
            return prefs;
        }

        public void Save(string settingsPath) {
            if (ActivityLog.Stopped) return;
            try {
                string path = PathFor(settingsPath);
                string dir = Path.GetDirectoryName(path);
                if (!string.IsNullOrEmpty(dir)) Directory.CreateDirectory(dir);
                var ser = new JavaScriptSerializer();
                var all = new Dictionary<string, object> {
                    { "autoFixLoader", AutoFixLoader },
                    { "soundEnabled", SoundEnabled },
                    { "autoUpdateOnStartup", AutoUpdateOnStartup },
                    { "launchWithGame", LaunchWithGame },
                    { "shareDiagnosticData", ShareDiagnosticData },
                    { "lastAutoUpdateTag", LastAutoUpdateTag ?? "" }
                };
                if (ReportTipShown) all["reportTipShown"] = true;
                if (AskBeforeGame != null) all["askBeforeGame"] = AskBeforeGame.Value;
                if (TurnedOff.Count > 0) { all["turnedOff"] = TurnedOff; all["turnedOffIn"] = TurnedOffIn; }
                string json = ser.Serialize(all);
                string temp = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
                try {
                    AtomicIo.WriteBeside(temp, path, json);
                    AtomicIo.PutInPlace(temp, path);
                } finally {
                    if (File.Exists(temp)) File.Delete(temp);
                }
            } catch { }
        }
    }

    public static class ForgeAudio {
        const uint SND_ASYNC = 0x0001;
        const uint SND_NODEFAULT = 0x0002;
        const uint SND_MEMORY = 0x0004;

        [DllImport("winmm.dll", SetLastError = false)]
        static extern bool PlaySound(IntPtr pszSound, IntPtr hmod, uint fdwSound);

        public static bool HeadlessSilent;
        public static bool Enabled = true;

        static readonly object LockObj = new object();
        static readonly Dictionary<ForgeSound, GCHandle> Pinned = new Dictionary<ForgeSound, GCHandle>();
        static bool initialized;

        public static Action<ForgeSound> Heard;  // a test hears what is played, also where nothing makes a sound

        public static void Play(ForgeSound sound) {
            if (Heard != null) Heard(sound);
            if (HeadlessSilent || !Enabled) return;
            try {
                IntPtr ptr = GetBufferPtr(sound);
                if (ptr != IntPtr.Zero)
                    PlaySound(ptr, IntPtr.Zero, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
            } catch { }
        }

        static IntPtr GetBufferPtr(ForgeSound sound) {
            lock (LockObj) {
                if (!initialized) {
                    initialized = true;
                    Bake(ForgeSound.Tab, BakeTab());
                    Bake(ForgeSound.ToggleOn, BakeToggleOn());
                    Bake(ForgeSound.ToggleOff, BakeToggleOff());
                    Bake(ForgeSound.ForgeImport, BakeForgeImport());
                    Bake(ForgeSound.Resolve, BakeResolve());
                    Bake(ForgeSound.Launch, BakeLaunch());
                    Bake(ForgeSound.Warn, BakeWarn());
                }
                GCHandle h;
                return Pinned.TryGetValue(sound, out h) ? h.AddrOfPinnedObject() : IntPtr.Zero;
            }
        }

        static void Bake(ForgeSound sound, byte[] wav) {
            if (wav == null || wav.Length == 0) return;
            Pinned[sound] = GCHandle.Alloc(wav, GCHandleType.Pinned);
        }

        static byte[] BuildWav(int sampleRate, double durationSec, Func<double, double> sampleAt) {
            int count = Math.Max(1, (int)(sampleRate * durationSec));
            int dataBytes = count * 2;
            var ms = new MemoryStream(44 + dataBytes);
            using (var bw = new BinaryWriter(ms, Encoding.ASCII, true)) {
                bw.Write(Encoding.ASCII.GetBytes("RIFF"));
                bw.Write(36 + dataBytes);
                bw.Write(Encoding.ASCII.GetBytes("WAVE"));
                bw.Write(Encoding.ASCII.GetBytes("fmt "));
                bw.Write(16);
                bw.Write((short)1);       // PCM
                bw.Write((short)1);       // mono
                bw.Write(sampleRate);
                bw.Write(sampleRate * 2); // byte rate
                bw.Write((short)2);       // block align
                bw.Write((short)16);      // bits per sample
                bw.Write(Encoding.ASCII.GetBytes("data"));
                bw.Write(dataBytes);
                for (int i = 0; i < count; i++) {
                    double t = (double)i / sampleRate;
                    double s = sampleAt(t);
                    if (s > 1.0) s = 1.0;
                    else if (s < -1.0) s = -1.0;
                    bw.Write((short)(s * 32767.0));
                }
            }
            return ms.ToArray();
        }

        // Crisp lacquered-wood hyoshigi tap (~55ms)
        static byte[] BakeTab() {
            return BuildWav(22050, 0.055, t => {
                double env = Math.Exp(-t * 78.0) * Math.Min(1.0, t / 0.002);
                double body = Math.Sin(2 * Math.PI * 740 * t) * 0.55
                            + Math.Sin(2 * Math.PI * 1480 * t) * 0.25
                            + Math.Sin(2 * Math.PI * 2210 * t) * 0.12;
                return body * env * 0.18;
            });
        }

        // Warm Amrita suzu chime — Japanese fifth D5 + A5 + soft D6 shimmer (~190ms)
        static byte[] BakeToggleOn() {
            return BuildWav(22050, 0.19, t => {
                double attack = Math.Min(1.0, t / 0.004);
                double e1 = Math.Exp(-t * 18.0) * attack;
                double e2 = Math.Exp(-t * 24.0) * attack;
                double s = Math.Sin(2 * Math.PI * 587.33 * t) * 0.50 * e1
                         + Math.Sin(2 * Math.PI * 880.00 * t) * 0.34 * e1
                         + Math.Sin(2 * Math.PI * 1174.66 * t) * 0.16 * e2;
                return s * 0.20;
            });
        }

        // Soft low lacquered wood settle (~90ms)
        static byte[] BakeToggleOff() {
            return BuildWav(22050, 0.09, t => {
                double env = Math.Exp(-t * 42.0) * Math.Min(1.0, t / 0.003);
                double freq = 340.0 - 110.0 * (t / 0.09);
                double s = Math.Sin(2 * Math.PI * freq * t) * 0.72
                         + Math.Sin(2 * Math.PI * (freq * 1.5) * t) * 0.20;
                return s * env * 0.16;
            });
        }

        // Forged steel anvil tink + golden harmonic bloom (~230ms)
        static byte[] BakeForgeImport() {
            return BuildWav(22050, 0.23, t => {
                double atk = Math.Min(1.0, t / 0.0018);
                double metal = Math.Exp(-t * 22.0) * (
                    Math.Sin(2 * Math.PI * 1760.0 * t) * 0.40 +
                    Math.Sin(2 * Math.PI * 2637.0 * t) * 0.26 +
                    Math.Sin(2 * Math.PI * 3520.0 * t) * 0.14);
                double bloom = Math.Exp(-t * 14.0) * Math.Sin(2 * Math.PI * 587.33 * t) * 0.35;
                return (metal + bloom) * atk * 0.20;
            });
        }

        // Ascending 3-note Hirajoshi koto arpeggio D5 -> E5 -> A5 (~270ms)
        static byte[] BakeResolve() {
            double[] notes = { 587.33, 659.25, 880.00 };
            double[] starts = { 0.0, 0.055, 0.11 };
            return BuildWav(22050, 0.27, t => {
                double sum = 0;
                for (int i = 0; i < notes.Length; i++) {
                    double dt = t - starts[i];
                    if (dt < 0) continue;
                    double env = Math.Exp(-dt * 20.0) * Math.Min(1.0, dt / 0.003);
                    sum += (Math.Sin(2 * Math.PI * notes[i] * dt) * 0.65
                          + Math.Sin(2 * Math.PI * notes[i] * 2.0 * dt) * 0.22) * env;
                }
                return sum * 0.15;
            });
        }

        // Deep shrine taiko thump + warm bronze gong shimmer (~380ms)
        static byte[] BakeLaunch() {
            return BuildWav(22050, 0.38, t => {
                double taikoEnv = Math.Exp(-t * 16.0) * Math.Min(1.0, t / 0.004);
                double taikoFreq = 98.0 * Math.Exp(-t * 5.0) + 46.0;
                double taiko = Math.Sin(2 * Math.PI * taikoFreq * t) * taikoEnv * 0.65;
                double gongEnv = Math.Exp(-t * 6.5) * Math.Min(1.0, t / 0.012);
                double gong = (Math.Sin(2 * Math.PI * 293.66 * t) * 0.45
                             + Math.Sin(2 * Math.PI * 440.00 * t) * 0.28
                             + Math.Sin(2 * Math.PI * 587.33 * t) * 0.15) * gongEnv;
                return (taiko + gong) * 0.24;
            });
        }

        // Muted low wood block warning (~120ms)
        static byte[] BakeWarn() {
            return BuildWav(22050, 0.12, t => {
                double env = Math.Exp(-t * 32.0) * Math.Min(1.0, t / 0.003);
                double s = Math.Sin(2 * Math.PI * 210.0 * t) * 0.65
                         + Math.Sin(2 * Math.PI * 315.0 * t) * 0.22;
                return s * env * 0.18;
            });
        }
    }
}
