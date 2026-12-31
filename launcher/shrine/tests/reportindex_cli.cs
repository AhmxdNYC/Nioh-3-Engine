// Parity harness for ReportIndex.cs (launcher/shrine/linux/test_reportindex_parity.py builds and runs it).
// in.json = {"sources": [{"path", "text", "size", "mtime", "trimmed", "kind"}], "meta": {k: v, "tree": [paths]}, "defaults": {"Section.Key": v}}
// Usage: reportindex_cli in.json out-index.json out-summary.md
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;
using System.Web.Script.Serialization;
using Shrine;

static class ReportIndexCli {
    static string Str(Dictionary<string, object> d, string k) { object v; return d != null && d.TryGetValue(k, out v) && v != null ? Convert.ToString(v, CultureInfo.InvariantCulture) : ""; }
    static long Num(Dictionary<string, object> d, string k, long dflt) { object v; return d != null && d.TryGetValue(k, out v) && v != null ? Convert.ToInt64(v, CultureInfo.InvariantCulture) : dflt; }
    static Dictionary<string, string> Map(object o) {
        var r = new Dictionary<string, string>();
        var d = o as Dictionary<string, object>;
        if (d != null) foreach (var kv in d) if (!(kv.Value is object[])) r[kv.Key] = Convert.ToString(kv.Value, CultureInfo.InvariantCulture);
        return r;
    }
    static int Main(string[] args) {
        var root = (Dictionary<string, object>)new JavaScriptSerializer { MaxJsonLength = int.MaxValue }.DeserializeObject(File.ReadAllText(args[0], Encoding.UTF8));
        var sources = new List<IndexSource>();
        foreach (Dictionary<string, object> s in (object[])root["sources"])
            sources.Add(new IndexSource(Str(s, "path"), Str(s, "text"), Num(s, "size", -1), Str(s, "mtime"), Num(s, "trimmed", 0), Str(s, "kind")));
        object meta, defs;
        root.TryGetValue("meta", out meta);
        root.TryGetValue("defaults", out defs);
        var tree = new List<string>();  // meta "tree": game-relative paths (list)
        var md = meta as Dictionary<string, object>;
        object tv;
        if (md != null && md.TryGetValue("tree", out tv) && tv is object[]) foreach (var x in (object[])tv) tree.Add(Convert.ToString(x, CultureInfo.InvariantCulture));
        var idx = ReportIndex.Build(sources, Map(meta), Map(defs), tree);
        File.WriteAllText(args[1], ReportIndex.ToJson(idx), new UTF8Encoding(false));
        if (args.Length > 2) File.WriteAllText(args[2], ReportIndex.RenderSummary(idx), new UTF8Encoding(false));
        return 0;
    }
}
