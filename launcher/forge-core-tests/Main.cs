using System;
using System.IO;

namespace Shrine {
    static partial class Verify {
        // Runs every check, also after a failed one. Exit code 0 = all passed. An argument runs only the groups with that text in the name.
        static int Main(string[] args) {
            Environment.SetEnvironmentVariable("N3_NO_REAL_SEND", "1");  // never the real report site (ForgeNet)
            ForgeAudio.HeadlessSilent = true;
            ActivityLog.RateLimitOn = false;
            if (args.Length == 4 && args[0] == "--uninstall") return UninstallMadeUpGame(args[1], args[2], args[3]);  // release/tests/test_uninstall.py
            string temp = Path.Combine(Path.GetTempPath(), "forge-core-" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(temp);
            try {
                foreach (var group in CoreGroups) {
                    if (args.Length > 0 && group.Method.Name.IndexOf(args[0], StringComparison.OrdinalIgnoreCase) < 0) continue;
                    try { group(temp); }
                    catch (Exception error) { Fail(group.Method.Name + " stopped: " + error); }
                }
            } finally { try { Directory.Delete(temp, true); } catch (IOException) { } catch (UnauthorizedAccessException) { } }
            Note(fails == 0 ? "CORE " + PassCount() + "/" + PassCount() : "CORE FAIL " + fails + " (passed " + PassCount() + ")");
            return fails == 0 ? 0 : 1;
        }
    }
}
