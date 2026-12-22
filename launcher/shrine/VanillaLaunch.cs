using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Web.Script.Serialization;

namespace Shrine {
    public sealed class VanillaResult {
        public bool IsVanilla;
        public int FilesMoved;
        public string Message;
    }

    // Reversible 1-click Vanilla mode: sidelines ASI loaders (dinput8/winmm/version) + Nioh3Engine.asi with SHA256 journal.
    public static class VanillaLaunch {
        public const string JournalFile = "shrine-vanilla.json";
        public const string ParkedSuffix = ".shrine-vanilla-off";
        static readonly string[] LoaderCandidates = new[] { "dinput8.dll", "winmm.dll", "version.dll", "Nioh3Engine.asi" };

        public static bool IsVanillaMode(string root) {
            if (string.IsNullOrEmpty(root)) return false;
            return File.Exists(EngineLayout.At(root, JournalFile));
        }

        public static VanillaResult EnterVanillaMode(string root) {
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root))
                throw new IOException("Choose the game folder first.");
            if (LiveBridge.IsGameRunning())
                throw new IOException("Close Nioh 3 before switching to Vanilla mode.");
            if (IsVanillaMode(root)) {
                return new VanillaResult { IsVanilla = true, FilesMoved = 0, Message = "Vanilla mode is already active. Launch Nioh 3 or click Restore Mods." };
            }

            var moved = new List<Dictionary<string, object>>();
            try {
                foreach (string name in LoaderCandidates) {
                    string active = EngineLayout.At(root, name);
                    string parked = active + ParkedSuffix;
                    if (!File.Exists(active)) continue;
                    if (AtomicIo.IsLink(active))
                        throw new IOException(name + " is a link. Vanilla switch cancelled safely.");
                    if (File.Exists(parked))
                        throw new IOException(Path.GetFileName(parked) + " already exists. Resolve it before switching to Vanilla.");
                    string hash = Sha256(active);
                    File.Move(active, parked);
                    moved.Add(new Dictionary<string, object> {
                        { "name", name },
                        { "parked", name + ParkedSuffix },
                        { "sha256", hash }
                    });
                }
            } catch {
                // Rollback any partial moves cleanly
                foreach (var rec in moved) {
                    string a = EngineLayout.At(root, (string)rec["name"]);
                    string p = EngineLayout.At(root, (string)rec["parked"]);
                    if (File.Exists(p) && !File.Exists(a)) File.Move(p, a);
                }
                throw;
            }

            bool hadSkins = RdbSkins.ReadAll(root).Any(s => s.Enabled);
            // The Shader Optimizer's DLL is parked with the loader, so it cannot put the game's shader files back itself.
            int shaders = ShaderFiles.PutBack(root, true);
            string shaderText = shaders == 0 ? "" : shaders + " game shader file" + (shaders == 1 ? "" : "s") + " put back";
            if (moved.Count == 0 && !hadSkins) {
                return new VanillaResult { IsVanilla = false, FilesMoved = 0, Message = "No active mod loader or outfit mod found — game is already vanilla."
                    + (shaders == 0 ? "" : " " + shaderText + ".") };
            }
            if (hadSkins) {
                RdbSkins.SyncPackageRdb(root, true);
            }

            var journal = new Dictionary<string, object> {
                { "schema", 1 },
                { "createdUtc", DateTime.UtcNow.ToString("o", CultureInfo.InvariantCulture) },
                { "hadSkins", hadSkins },
                { "files", moved }
            };
            string json = new JavaScriptSerializer().Serialize(journal);
            AtomicIo.WriteBytesAtomic(root, EngineLayout.At(root, JournalFile), new UTF8Encoding(false).GetBytes(json), "Vanilla journal is a link.");

            return new VanillaResult {
                IsVanilla = true,
                FilesMoved = moved.Count,
                Message = "Vanilla mode ready (" + moved.Count + " loader file" + (moved.Count == 1 ? "" : "s") + " sidelined"
                    + (hadSkins ? " & outfit RDB restored to vanilla" : "")
                    + (shaders == 0 ? "" : ", " + shaderText) + "). Click Restore Mods anytime."
            };
        }

        public static VanillaResult RestoreMods(string root) {
            if (string.IsNullOrEmpty(root) || !Directory.Exists(root))
                throw new IOException("Choose the game folder first.");
            if (LiveBridge.IsGameRunning())
                throw new IOException("Close Nioh 3 before restoring mods.");
            string journalPath = EngineLayout.At(root, JournalFile);
            if (!File.Exists(journalPath)) {
                return new VanillaResult { IsVanilla = false, FilesMoved = 0, Message = "Mods are already active." };
            }
            if (AtomicIo.IsLink(journalPath))
                throw new IOException("shrine-vanilla.json is a link. Left alone.");

            var obj = new JavaScriptSerializer().DeserializeObject(File.ReadAllText(journalPath, Encoding.UTF8)) as Dictionary<string, object>;
            if (obj == null || !obj.ContainsKey("files") || !(obj["files"] is object[]))
                throw new IOException("shrine-vanilla.json is malformed.");

            int restored = 0;
            foreach (var raw in (object[])obj["files"]) {
                var rec = raw as Dictionary<string, object>;
                if (rec == null) continue;
                string name = Convert.ToString(rec["name"], CultureInfo.InvariantCulture);
                string parkedName = Convert.ToString(rec["parked"], CultureInfo.InvariantCulture);
                string expectedHash = Convert.ToString(rec["sha256"], CultureInfo.InvariantCulture);
                string active = EngineLayout.At(root, name);
                string parked = EngineLayout.At(root, parkedName);
                AtomicIo.EnsureInsideRoot(root, active, "Restore path leaves the game folder.");
                AtomicIo.EnsureInsideRoot(root, parked, "Parked path leaves the game folder.");
                if (!File.Exists(parked)) continue;
                if (File.Exists(active))
                    throw new IOException(name + " already exists in the game folder. Refusing to overwrite.");
                string actualHash = Sha256(parked);
                if (!string.IsNullOrEmpty(expectedHash) && !string.Equals(actualHash, expectedHash, StringComparison.OrdinalIgnoreCase))
                    throw new IOException(parkedName + " hash changed while parked. Refusing to restore.");
                File.Move(parked, active);
                restored++;
            }

            File.Delete(journalPath);
            bool restoredSkins = obj.ContainsKey("hadSkins") && Convert.ToBoolean(obj["hadSkins"], CultureInfo.InvariantCulture);
            if (restoredSkins || RdbSkins.ReadAll(root).Any(s => s.Enabled)) {
                RdbSkins.SyncPackageRdb(root, false);
            }
            return new VanillaResult {
                IsVanilla = false,
                FilesMoved = restored,
                Message = "Mods restored (" + restored + " file" + (restored == 1 ? "" : "s") + " verified & returned"
                    + (restoredSkins ? ", outfits re-applied" : "") + ")."
            };
        }

        static string Sha256(string path) {
            using (var sha = SHA256.Create())
            using (var fs = File.OpenRead(path))
                return BitConverter.ToString(sha.ComputeHash(fs)).Replace("-", "");
        }
    }
}
