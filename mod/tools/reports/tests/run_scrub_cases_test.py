r"""Every scrubber of a report gives the same answer (tests/scrub_cases.json): Mod Forge for Windows (C#), Mod Forge for Linux (Python) and
the emergency capture script (PowerShell). The Reports DLL runs the same cases in reports_core_test.cpp. No game, no network, made-up names.
"""
import json
import pathlib
import re
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parents[3]
CASES = HERE / "scrub_cases.json"
SECRETS = HERE / "secret_cases.json"  # keys, passwords and names in settings files and logs
CSC = pathlib.Path(r"C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe")
bad = []


def check(who, got):
    cases = json.loads(CASES.read_text(encoding="utf-8"))
    assert len(got) == len(cases) > 30, (who, len(got))
    for c, (once, twice) in zip(cases, got):
        if once != c["out"] or twice != once:
            bad.append(f"{who}: {c['name']}\n  got  {once!a}\n  want {c['out']!a}")
    print(f"{who}: {len(got)} cases")


def check_secrets(who, got):
    cases = json.loads(SECRETS.read_text(encoding="utf-8"))
    assert len(got) == len(cases) > 8, (who, len(got))
    for c, text in zip(cases, got):
        for part in c["gone"]:
            if part in text:
                bad.append(f"{who}: {c['name']}: still there: {part!a}\n  in {text!a}")
        for part in c["kept"]:
            if part not in text:
                bad.append(f"{who}: {c['name']}: lost: {part!a}\n  in {text!a}")
    print(f"{who}: {len(got)} secret cases")


def site():
    """The site is the second look: what it takes out of any text is the same as Mod Forge's."""
    import importlib.util
    for name in ("api/crash.py", "feedback-api/report_api.py"):
        spec = importlib.util.spec_from_file_location("site_" + pathlib.Path(name).stem, REPO / "site" / name)
        m = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(m)
        for c in json.loads(SECRETS.read_text(encoding="utf-8")):
            text = m.scrub(c["in"]) if c.get("text") else ""
            bad.extend(f"{name}: {c['name']}: still there: {p!a}" for p in c["gone"] if p in text)
            bad.extend(f"{name}: {c['name']}: lost: {p!a}" for p in c["kept"] if c.get("text") and p not in text)
        if m.scrub("mail made.up@mail.invalid now") != "mail <mail> now":
            bad.append(name + ": a mail address stays")
    print("site: both receivers")


def forge_file(name):
    return next(p for d in ("forge-core", "shrine") for p in [REPO / "launcher" / d / name] if p.is_file())


def python():
    linux = REPO / "launcher/shrine/linux"
    if not (linux / "shrine_report.py").is_file():
        return print("Python: Mod Forge has no Python part here")
    sys.path.insert(0, str(linux))
    import shrine_report as r
    got = []
    for c in json.loads(CASES.read_text(encoding="utf-8")):
        def run(text):
            return r.scrub_as(text, c["game"], (c["profile"],), c["users"], c["pc"])
        got.append((run(c["in"]), run(run(c["in"]))))
    check("Python", got)
    check_secrets("Python", [(r.secrets_out if c.get("text") else r.drop_secrets)(c["in"]) for c in json.loads(SECRETS.read_text(encoding="utf-8"))])


def run_json(args, out):
    r = subprocess.run(args, capture_output=True, text=True, timeout=300)
    assert r.returncode == 0 and out.is_file(), (args[0], r.stdout[-3000:], r.stderr[-3000:])
    return json.loads(out.read_text(encoding="utf-8-sig"))


def csharp(tmp):
    s = forge_file("ForgeReport.cs").read_text(encoding="utf-8-sig")
    m = re.search(r"\n    public static class ForgeScrub \{.*?\n    \}\n", s.replace("\r\n", "\n"), re.S)
    (tmp / "t.cs").write_text("using System; using System.Collections; using System.Collections.Generic; using System.Globalization; using System.IO;\n"
        "using System.Linq; using System.Text; using System.Text.RegularExpressions; using System.Web.Script.Serialization;\nnamespace Shrine {" + m[0] + r"""
    static class T {
        static void Main(string[] a) {
            var js = new JavaScriptSerializer();
            var got = new List<string[]>();
            foreach (var c in js.Deserialize<List<Dictionary<string, object>>>(File.ReadAllText(a[0]))) {
                Func<string, string> run = t => ForgeScrub.Apply(t, (string)c["game"], new[] { (string)c["profile"] }, ((ArrayList)c["users"]).Cast<string>().ToArray(), (string)c["pc"]);
                got.Add(new[] { run((string)c["in"]), run(run((string)c["in"])) });
            }
            File.WriteAllText(a[1], js.Serialize(got), new UTF8Encoding(false));
            var clean = new List<string>();
            foreach (var c in js.Deserialize<List<Dictionary<string, object>>>(File.ReadAllText(a[2])))
                clean.Add(c.ContainsKey("text") ? ForgeScrub.Secrets((string)c["in"]) : ForgeScrub.DropSecrets((string)c["in"]));
            File.WriteAllText(a[3], js.Serialize(clean), new UTF8Encoding(false));
        }
    }
}
""", encoding="utf-8-sig")
    # the names of the lines to take out stand in the mods' catalog, which Mod Forge carries
    sys.path.insert(0, str(REPO / "release"))
    import gen_modules
    shipped = tmp / "ShippedMods.cs"
    shipped.write_text(gen_modules.forge_text("cs"), encoding="utf-8-sig")
    r = subprocess.run([str(CSC), "/nologo", f"/out:{tmp / 't.exe'}", "/r:System.Web.Extensions.dll", f"/resource:{REPO / 'mod/settings/catalog.json'},Shrine.catalog.json",
        str(tmp / "t.cs"), str(forge_file("SettingsCatalog.cs")), str(forge_file("ModCatalog.cs")), str(shipped)], capture_output=True, text=True)
    assert r.returncode == 0, r.stdout
    check("C#", run_json([str(tmp / "t.exe"), str(CASES), str(tmp / "cs.json"), str(SECRETS), str(tmp / "cs2.json")], tmp / "cs.json"))
    check_secrets("C#", json.loads((tmp / "cs2.json").read_text(encoding="utf-8-sig")))


def powershell(tmp):
    s = (REPO / "tools/Nioh3-Emergency-Capture.cmd").read_text(encoding="ascii")
    part = s[s.index("# --- scrub ("):s.index("# --- end of scrub ---")]
    (tmp / "t.ps1").write_text(part + r"""
$cases = Get-Content -LiteralPath $args[0] -Raw | ConvertFrom-Json
$got = foreach ($c in $cases) {
    $rule = New-Scrub $c.game @($c.profile) @($c.users) $c.pc
    $once = Scrub-With $rule $c.in
    , @($once, (Scrub-With $rule $once))
}
[IO.File]::WriteAllText($args[1], (ConvertTo-Json @($got) -Depth 4))
""", encoding="ascii")
    check("PowerShell", run_json(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(tmp / "t.ps1"), str(CASES), str(tmp / "ps.json")], tmp / "ps.json"))


python()
site()
if CSC.is_file():
    with tempfile.TemporaryDirectory(prefix="n3-scrub-") as d:
        csharp(pathlib.Path(d))
        powershell(pathlib.Path(d))
if bad:
    sys.exit("\n".join(bad) + f"\nFAILED: {len(bad)}")
print("ALL PASSED: every scrubber gives the same answer")
