@echo off
setlocal
title Nioh 3 Emergency Freeze / Slow-Load Capture
powershell -NoProfile -ExecutionPolicy Bypass -Command "& ([ScriptBlock]::Create(((Get-Content -LiteralPath '%~f0' -Raw) -split ('###PS'+'_'+'START###'), 2)[1])) %*"
set "RC=%ERRORLEVEL%"
if not "%~1"=="--dry-run" ( echo. & pause )
exit /b %RC%

###PS_START###
$ErrorActionPreference = 'Continue'
$DryRun = $args -contains '--dry-run'
$WaitSec = 30
for ($i = 0; $i -lt $args.Count; $i++) {
    if ($args[$i] -eq '--wait' -and ($i + 1) -lt $args.Count) {
        [int]::TryParse($args[$i + 1], [ref]$WaitSec) | Out-Null
    }
}
if ($WaitSec -lt 5) { $WaitSec = 5 }
if ($WaitSec -gt 300) { $WaitSec = 300 }

Write-Host "============================================================" -ForegroundColor Yellow
Write-Host "  Nioh 3 Emergency Freeze / Slow-Load Diagnostic Capture" -ForegroundColor Yellow
Write-Host "============================================================" -ForegroundColor Yellow
Write-Host ""
Write-Host "This tool launches Nioh 3, monitors it for $WaitSec seconds"
Write-Host "(stopping early if a crash or Fatal Error popup appears),"
Write-Host "scrubs your Windows username, saves a local copy, and uploads"
Write-Host "a diagnostic snapshot so the mod team can diagnose freezes."
Write-Host ""

function Find-Nioh3Root {
    $candidates = New-Object System.Collections.Generic.List[string]
    $candidates.Add((Get-Location).Path)
    $candidates.Add("C:\Program Files (x86)\Steam\steamapps\common\Nioh3")
    $candidates.Add("C:\Program Files\Steam\steamapps\common\Nioh3")
    foreach ($drv in @('C','D','E','F','G','H')) {
        $candidates.Add("${drv}:\SteamLibrary\steamapps\common\Nioh3")
        $candidates.Add("${drv}:\Games\Steam\steamapps\common\Nioh3")
    }
    try {
        $steamPath = (Get-ItemProperty -Path 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath
        if ($steamPath) {
            $sp = $steamPath -replace '/', '\'
            $candidates.Add(([System.IO.Path]::Combine($sp, "steamapps\common\Nioh3")))
            $vdf = Join-Path $sp "steamapps\libraryfolders.vdf"
            if (Test-Path -LiteralPath $vdf) {
                foreach ($m in [regex]::Matches((Get-Content -LiteralPath $vdf -Raw), '"path"\s+"([^"]+)"')) {
                    $lib = $m.Groups[1].Value -replace '\\\\', '\'
                    $candidates.Add(([System.IO.Path]::Combine($lib, "steamapps\common\Nioh3")))
                }
            }
        }
    } catch {}
    foreach ($c in ($candidates | Select-Object -Unique)) {
        if ($c -and (Test-Path -LiteralPath (Join-Path $c "Nioh3.exe"))) { return $c }
    }
    return $null
}

# --- scrub (the rules of the Reports DLL, mod/tools/reports/src/scrub_calc.h; tests/scrub_cases.json runs through this copy too) ---
function New-Scrub([string]$game, [string[]]$profiles, [string[]]$users, [string]$pc) {
    $end = '(?![A-Za-z0-9_])'
    $start = '(?:(?<![A-Za-z0-9_])|(?<=(?<!\\)\\[nrtbf])|(?<=(?<!\\)\\\\\\[nrtbf])|(?<=(?<!\\)\\u[0-9A-Fa-f]{4}))'
    $folders = '(?<k2>(?:(?<![\\/])[\\/]+(?:users|home)|(?:(?<![\\/])[\\/]+|' + $start + ')run[\\/]+media|(?<![A-Za-z0-9_.\-)\\/\u0080-\uFFFF])[\\/]+media)[\\/]+)(?<name>(?:\\u[0-9A-Fa-f]{4}|[^\\/"<>|:*\r\n\t])+)'
    $paths = @{}; $names = @{}
    $add = {
        param($to, [string]$value, [string]$kind)
        $value = $value.TrimEnd('\', '/')
        if ([Text.Encoding]::UTF8.GetByteCount($value) -ge 3 -and -not $to.ContainsKey($value)) { $to[$value] = $kind }
    }
    foreach ($p in @(, @($game, 'game')) + @($profiles | ForEach-Object { , @($_, 'home') })) {
        $value = ([string]$p[0]).TrimEnd('\', '/')
        $owners = @([regex]::Matches($value, $folders, 'IgnoreCase, CultureInvariant') | ForEach-Object { $_.Groups['name'].Value })
        foreach ($o in $owners) { if ($o -ne 'public') { & $add $names $o 'user' } }  # its owner may have another name than the account
        if (($p[1] -eq 'home' -and $owners.Count) -or $value.Length -lt 4 -or $value -notmatch '[\\/]') { continue }
        & $add $paths $value $p[1]
        if ($value -match '^[zZ]:[\\/]') { & $add $paths $value.Substring(2) $p[1] }  # Proton's drive for "/"
    }
    foreach ($u in $users) { & $add $names $u 'user' }
    & $add $names $pc 'pc'
    $fit = {  # any slashes, any number of them; a letter outside ASCII also fits what a log makes of it
        param([string]$value)
        $lossy = [regex]::Matches($value, '[A-Za-z0-9]').Count -ge 3
        $out = ''
        foreach ($m in [regex]::Matches($value, '[\\/]+|[\u0080-\uFFFF]+|[^\\/\u0080-\uFFFF]+')) {
            $c = [int]$m.Value[0]
            if ($c -eq 92 -or $c -eq 47) { $out += '[\\/]+' }
            elseif ($c -lt 128) { $out += [regex]::Escape($m.Value) }
            elseif ($lossy) { $out += '(?:' + $m.Value + '|(?:[?\uFFFD]|\\u[0-9A-Fa-f]{4}){1,' + ($m.Length * 4) + '})' }
            else { $out += $m.Value }
        }
        $out
    }
    $all = @('(?<own><user>|<pc>|<steamid>|<mail>|<game>|<redacted>|%USERPROFILE%|\$HOME' + $end + ')')
    foreach ($v in $paths.Keys | Sort-Object Length -Descending) {
        $all += $(if ($v[0] -eq '\' -or $v[0] -eq '/') { '(?<![A-Za-z0-9_\\/])' }) + '(?<' + $paths[$v] + '>' + (& $fit $v) + ')' + $end
    }
    $all += $folders
    foreach ($v in $names.Keys | Sort-Object Length -Descending) { $all += $start + '(?<' + $names[$v] + '>' + (& $fit $v) + ')' + $end }
    $all += '(?<k3>(?<![\\/])[\\/]+userdata[\\/]+)(?<sid>[0-9]{5,})|(?<![0-9])(?<sid>7656119[0-9]{10})(?![0-9])'
    return New-Object Text.RegularExpressions.Regex ($all -join '|'), 'IgnoreCase, CultureInvariant'
}
$ScrubPut = [Text.RegularExpressions.MatchEvaluator] {
    param($m)
    if ($m.Groups['own'].Success) { return $m.Value }
    $to = if ($m.Groups['game'].Success) { '<game>' } elseif ($m.Groups['sid'].Success) { '<steamid>' } elseif ($m.Groups['pc'].Success) { '<pc>' } else { '<user>' }
    return $m.Groups['k2'].Value + $m.Groups['k3'].Value + $to
}
$ScrubMail = '(?<![A-Za-z0-9._%+\-''\u0080-\uFFFF])(?<k1>(?:(?<=(?<!\\)\\)(?:u[0-9A-Fa-f]{4}|[nrtbf]))?)[A-Za-z0-9._%+\-''\u0080-\uFFFF]+@(?![.\-])(?:[A-Za-z0-9\-\u0080-\uFFFF]*\.)+[A-Za-z\u0080-\uFFFF]{2,}'
function Scrub-With([regex]$rule, [string]$text) {
    if (-not $text) { return '' }
    return $rule.Replace([regex]::Replace($text, $ScrubMail, '${k1}<mail>'), $ScrubPut)
}
function Scrub-User([string]$text) {
    if (-not $script:ScrubRule) { $script:ScrubRule = New-Scrub $gameRoot @($env:USERPROFILE) @($env:USERNAME) $env:COMPUTERNAME }
    return Scrub-With $script:ScrubRule $text
}
# --- end of scrub ---

function Get-FileTail([string]$path, [int]$maxChars) {
    if (-not (Test-Path -LiteralPath $path)) { return "(not present)" }
    try {
        $raw = Get-Content -LiteralPath $path -Raw -ErrorAction Stop
        if (-not $raw) { return "(empty)" }
        if ($raw.Length -le $maxChars) { return $raw }
        $headLen = [Math]::Min(6000, [int]($maxChars / 3))
        $tailLen = $maxChars - $headLen - 64
        return $raw.Substring(0, $headLen) + "`r`n... [trimmed $($raw.Length - $headLen - $tailLen) chars] ...`r`n" + $raw.Substring($raw.Length - $tailLen)
    } catch {
        return "(read failed: $($_.Exception.Message))"
    }
}

$gameRoot = Find-Nioh3Root
if (-not $gameRoot) {
    if ($DryRun) { $dumpOut = $env:N3_DRY_DUMP; if ($dumpOut) { [System.IO.File]::WriteAllText($dumpOut, $jsonBody, (New-Object System.Text.UTF8Encoding($false))) } throw "Nioh3.exe not found in dry-run." }
    $gameRoot = Read-Host "Could not auto-find Nioh3.exe. Paste your Nioh 3 folder path"
    $gameRoot = $gameRoot.Trim().Trim('"')
    if (-not (Test-Path -LiteralPath (Join-Path $gameRoot "Nioh3.exe"))) {
        Write-Host "ERROR: Nioh3.exe not found in '$gameRoot'." -ForegroundColor Red
        exit 1
    }
}
Write-Host "Found Nioh 3 folder: $gameRoot" -ForegroundColor Green

$userNote = "Emergency boot/freeze capture (${WaitSec}s)"
if (-not $DryRun) {
    $typed = Read-Host "Optional short note (e.g. 'freezes on autosave screen', Enter to skip)"
    if ($typed -and $typed.Trim().Length -gt 0) {
        $userNote = "Emergency capture (${WaitSec}s): " + $typed.Trim()
    }
}

# Check for Win32 dialog helper (detects Nioh 3 'Fatal error!' message boxes)
Add-Type -TypeDefinition @"
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
public static class N3WinCheck {
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc p, IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder sb, int n);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder sb, int n);
    public static List<string> FindDialogs(int pid) {
        var res = new List<string>();
        EnumWindows((h, l) => {
            uint wp; GetWindowThreadProcessId(h, out wp);
            if ((int)wp != pid || !IsWindowVisible(h)) return true;
            var cls = new StringBuilder(128); var ttl = new StringBuilder(256);
            GetClassName(h, cls, 128); GetWindowText(h, ttl, 256);
            string c = cls.ToString(), t = ttl.ToString();
            if (c == "#32770" || t.IndexOf("fatal", StringComparison.OrdinalIgnoreCase) >= 0 || t.IndexOf("error", StringComparison.OrdinalIgnoreCase) >= 0)
                res.Add(c + ": " + t);
            return true;
        }, IntPtr.Zero);
        return res;
    }
}
"@ -ErrorAction SilentlyContinue

$launchState = "dry-run (game not launched)"
$procSummary = "not running"
$loadedModsList = @()
$dialogsSeen = @()
$samples = New-Object System.Collections.Generic.List[string]

if (-not $DryRun) {
    $existing = Get-Process -Name "Nioh3" -ErrorAction SilentlyContinue
    if ($existing) {
        Write-Host "Nioh3.exe is already running (PID $($existing[0].Id)) ? capturing live state for $WaitSec s..." -ForegroundColor Cyan
        $pidTarget = $existing[0].Id
        $launchState = "attached to already-running Nioh3.exe"
    } else {
        Write-Host "Launching Nioh 3 via Steam..." -ForegroundColor Cyan
        Start-Process "steam://rungameid/3681010"
        $pidTarget = $null
        for ($w = 0; $w -lt 45; $w++) {
            $p = Get-Process -Name "Nioh3" -ErrorAction SilentlyContinue | Select-Object -First 1
            if ($p) { $pidTarget = $p.Id; break }
            Start-Sleep -Seconds 1
        }
        if (-not $pidTarget) {
            $launchState = "Nioh3.exe did not start within 45s after Steam launch"
            Write-Host "WARNING: $launchState" -ForegroundColor Yellow
        } else {
            $launchState = "launched via Steam (PID $pidTarget)"
        }
    }

    if ($pidTarget) {
        Write-Host "Monitoring PID $pidTarget for $WaitSec seconds..." -ForegroundColor Cyan
        for ($s = 1; $s -le $WaitSec; $s++) {
            $proc = Get-Process -Id $pidTarget -ErrorAction SilentlyContinue
            if (-not $proc) {
                $samples.Add("t=${s}s: EXITED")
                $procSummary = "exited early at t=${s}s"
                Write-Host "  t=${s}s: Nioh3.exe exited early!" -ForegroundColor Red
                break
            }
            $dlgs = @()
            try { $dlgs = [N3WinCheck]::FindDialogs($pidTarget) } catch {}
            $wsMb = [Math]::Round($proc.WorkingSet64 / 1MB, 1)
            $pmMb = [Math]::Round($proc.PrivateMemorySize64 / 1MB, 1)
            $cpuS = [Math]::Round($proc.CPU, 2)
            $resp = $proc.Responding
            $thrs = $proc.Threads.Count
            $line = "t=${s}s: alive responding=$resp cpu=${cpuS}s ws=${wsMb}MB priv=${pmMb}MB threads=$thrs"
            if ($dlgs.Count -gt 0) {
                $dialogsSeen = $dlgs
                $line += " DIALOG=" + ($dlgs -join " | ")
                $samples.Add($line)
                $procSummary = "FATAL/ERROR DIALOG at t=${s}s: " + ($dlgs -join " | ")
                Write-Host "  $line" -ForegroundColor Red
                break
            }
            if ($s -eq 1 -or ($s % 5) -eq 0 -or $s -eq $WaitSec -or (-not $resp)) {
                $samples.Add($line)
                Write-Host "  $line"
            }
            if ($s -eq $WaitSec) {
                $procSummary = "still running at t=${WaitSec}s (responding=$resp, cpu=${cpuS}s, ws=${wsMb}MB, threads=$thrs)"
                try {
                    $loadedModsList = $proc.Modules | Where-Object {
                        $_.FileName -like "$gameRoot*" -or $_.ModuleName -like "*.asi" -or $_.ModuleName -match "(?i)dinput8|dxgi|reshade|optiscaler|winmm|version"
                    } | ForEach-Object { "$($_.ModuleName) ($($_.ModuleMemorySize) B)" }
                } catch {}
            }
            Start-Sleep -Seconds 1
        }
    }
}

# System & Mod Inventory
$cpuName = try { (Get-CimInstance Win32_Processor | Select-Object -First 1 -ExpandProperty Name).Trim() } catch { "unknown" }
$gpuName = try { ((Get-CimInstance Win32_VideoController | Select-Object -ExpandProperty Name) -join " + ").Trim() } catch { "unknown" }
$osInfo  = try { $o = Get-CimInstance Win32_OperatingSystem; "$($o.Caption) $($o.Version) RAM=$([Math]::Round($o.TotalVisibleMemorySize/1024))MB Free=$([Math]::Round($o.FreePhysicalMemory/1024))MB" } catch { "Windows" }
$exeVer  = try { (Get-Item -LiteralPath (Join-Path $gameRoot "Nioh3.exe")).VersionInfo.FileVersion } catch { "unknown" }

$modFiles = @()
foreach ($pat in @("*.asi","*.asi.shrine-off","dinput8.dll","winmm.dll","version.dll","dxgi.dll","ReShade64.dll","d3d12.dll")) {
    foreach ($f in (Get-ChildItem -LiteralPath $gameRoot -Filter $pat -File -ErrorAction SilentlyContinue)) {
        $h = try { (Get-FileHash -LiteralPath $f.FullName -Algorithm SHA256).Hash.Substring(0,12).ToLower() } catch { "?" }
        $fv = try { $f.VersionInfo.FileVersion } catch { "" }
        $modFiles += "  $($f.Name)  sha256=$h  size=$($f.Length)  ver=$fv"
    }
}
$plugDir = Join-Path $gameRoot "plugins"
if (Test-Path -LiteralPath $plugDir) {
    foreach ($f in (Get-ChildItem -LiteralPath $plugDir -File -ErrorAction SilentlyContinue)) {
        $modFiles += "  plugins\$($f.Name)  size=$($f.Length)"
    }
}

# Layout 2 keeps Engine Fix's files in Performance\EngineFix\; layout 1 in the game root.
$efDir = Join-Path $gameRoot "Performance\EngineFix"
if (-not (Test-Path -LiteralPath (Join-Path $efDir "Nioh3EngineFix.log"))) { $efDir = $gameRoot }
$efLog = Get-FileTail (Join-Path $efDir "Nioh3EngineFix.log") 60000
$efVer = "unknown"
if ($efLog -match "Nioh3EngineFix (\d+\.\d+\.\d+)") { $efVer = $Matches[1] }
$hbLog = Get-FileTail (Join-Path $efDir "Nioh3EngineFix-heartbeat.txt") 20000
$crashLatest = Get-FileTail (Join-Path $efDir "Nioh3EngineFix-crash-latest.txt") 18000

# 2.0.28: every mod log (root, Mods\<mod>\, Performance\<mod>\; side mods write Nioh3<Mod>.log now), never outside the game folder
function Find-ModLogs([string]$root) {
    $dirs = @($root)
    foreach ($top in @("Mods", "Performance")) {
        $p = Join-Path $root $top
        if (Test-Path -LiteralPath $p) {
            $dirs += @(Get-ChildItem -LiteralPath $p -Directory -ErrorAction SilentlyContinue |
                Where-Object { -not ($_.Attributes -band [IO.FileAttributes]::ReparsePoint) } | ForEach-Object { $_.FullName })
        }
    }
    $out = @()
    foreach ($d in $dirs) {
        $out += @(Get-ChildItem -LiteralPath $d -File -ErrorAction SilentlyContinue | Where-Object {
            ($_.Name -like "*.log" -or $_.Name -like "*.log.old" -or $_.Name -like "*.skipped.txt") -and
            -not ($_.Attributes -band [IO.FileAttributes]::ReparsePoint) })
    }
    return @($out | Sort-Object LastWriteTimeUtc -Descending)
}
function Rel-Path([string]$root, [string]$full) {
    if ($full.StartsWith($root, [StringComparison]::OrdinalIgnoreCase)) { return $full.Substring($root.Length).TrimStart('\', '/') }
    return [IO.Path]::GetFileName($full)
}
function Read-Shared([string]$path, [long]$maxBytes) {  # the game may hold the log open: share read/write/delete
    $fs = [IO.File]::Open($path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete)
    try {
        $len = $fs.Length
        $start = 0
        if ($maxBytes -gt 0 -and $len -gt $maxBytes) { $start = $len - $maxBytes }
        [void]$fs.Seek($start, [IO.SeekOrigin]::Begin)
        $buf = New-Object byte[] ([int]($len - $start))
        $got = 0
        while ($got -lt $buf.Length) { $n = $fs.Read($buf, $got, $buf.Length - $got); if ($n -le 0) { break }; $got += $n }
        return @{ Text = [Text.Encoding]::UTF8.GetString($buf, 0, $got); Size = $len; Kept = $got }
    } finally { $fs.Dispose() }
}
$allLogs = @(Find-ModLogs $gameRoot)

$iniClean = "(not present)"
$iniPath = Join-Path $efDir "Nioh3EngineFix.ini"
if (Test-Path -LiteralPath $iniPath) {
    $iniLines = Get-Content -LiteralPath $iniPath -ErrorAction SilentlyContinue | Where-Object {
        $t = $_.Trim(); $t.Length -gt 0 -and -not $t.StartsWith(";") -and -not $t.StartsWith("#")
    }
    $iniClean = ($iniLines -join "`r`n")
}

$nowIso = (Get-Date).ToString("yyyy-MM-ddTHH:mm:ss")
$sb = New-Object System.Text.StringBuilder
[void]$sb.AppendLine("Nioh 3 Emergency Freeze / Slow-Load Report")
[void]$sb.AppendLine("==========================================")
[void]$sb.AppendLine("time:      $nowIso (local)")
[void]$sb.AppendLine("launch:    $launchState")
[void]$sb.AppendLine("process:   $procSummary")
[void]$sb.AppendLine("Nioh3.exe: $exeVer")
[void]$sb.AppendLine("OS:        $osInfo")
[void]$sb.AppendLine("CPU:       $cpuName")
[void]$sb.AppendLine("GPU:       $gpuName")
[void]$sb.AppendLine("")
[void]$sb.AppendLine("-- process timeline --")
foreach ($s in $samples) { [void]$sb.AppendLine("  $s") }
[void]$sb.AppendLine("")
[void]$sb.AppendLine("-- root mod / loader files --")
foreach ($m in $modFiles) { [void]$sb.AppendLine($m) }
if ($loadedModsList.Count -gt 0) {
    [void]$sb.AppendLine("")
    [void]$sb.AppendLine("-- loaded game-dir / proxy modules --")
    foreach ($lm in $loadedModsList) { [void]$sb.AppendLine("  $lm") }
}
[void]$sb.AppendLine("")
[void]$sb.AppendLine("-- Nioh3EngineFix-heartbeat.txt --")
[void]$sb.AppendLine($hbLog)
[void]$sb.AppendLine("")
[void]$sb.AppendLine("-- Nioh3EngineFix.log --")
[void]$sb.AppendLine($efLog)
[void]$sb.AppendLine("")
[void]$sb.AppendLine("-- every mod log ($($allLogs.Count); path, bytes, modified UTC; whole files in the logs zip) --")
foreach ($f in $allLogs) {
    [void]$sb.AppendLine("  $(Rel-Path $gameRoot $f.FullName)`t$($f.Length)`t$($f.LastWriteTimeUtc.ToString('yyyy-MM-ddTHH:mm:ssZ'))")
}
[void]$sb.AppendLine("")
$tailEach = [Math]::Max(2000, [Math]::Min(8000, [int](80000 / [Math]::Max(1, $allLogs.Count))))
foreach ($f in $allLogs) {
    if ($f.Name -ieq "Nioh3EngineFix.log" -and $f.DirectoryName -ieq $efDir) { continue }  # its tail is above
    $t = try { (Read-Shared $f.FullName $tailEach).Text } catch { "(read failed: $($_.Exception.Message))" }
    [void]$sb.AppendLine("-- $(Rel-Path $gameRoot $f.FullName) (last part) --")
    [void]$sb.AppendLine($t)
    [void]$sb.AppendLine("")
}
[void]$sb.AppendLine("-- Nioh3EngineFix-crash-latest.txt --")
[void]$sb.AppendLine($crashLatest)
[void]$sb.AppendLine("")
[void]$sb.AppendLine("-- Nioh3EngineFix.ini (active keys) --")
[void]$sb.AppendLine($iniClean)

$snapshot = Scrub-User $sb.ToString()
if ($snapshot.Length -gt 215000) {
    $snapshot = $snapshot.Substring(0, 214900) + "`r`n...(trimmed to fit 220 KB)"
}

# Every log whole in a zip (scrubbed), cut to head-less tails only when the zip would pass the 10 MB upload limit.
# logs.tsv lists path, size, modified, included and trimmed bytes. tools/triage/triage.py rebuilds REPORT_INDEX.json from it.
Add-Type -AssemblyName System.IO.Compression
function Build-LogZip($logs, [string]$root, [long]$tailBytes, [string]$reportText) {
    $ms = New-Object IO.MemoryStream
    $zip = New-Object IO.Compression.ZipArchive($ms, [IO.Compression.ZipArchiveMode]::Create, $true)
    $rows = New-Object System.Collections.Generic.List[string]
    $rows.Add("path`tsize`tmodified_utc`tincluded_bytes`ttrimmed_bytes")
    $put = {
        param($name, $text)
        $e = $zip.CreateEntry($name, [IO.Compression.CompressionLevel]::Optimal)
        $w = New-Object IO.StreamWriter($e.Open(), (New-Object Text.UTF8Encoding($false)))
        $w.Write($text); $w.Dispose()
    }
    & $put "report.txt" $reportText
    foreach ($f in $logs) {
        $rel = (Rel-Path $root $f.FullName) -replace '\\', '/'
        try { $r = Read-Shared $f.FullName $tailBytes } catch { continue }
        & $put ("logs/" + $rel) (Scrub-User $r.Text)
        $rows.Add("logs/$rel`t$($r.Size)`t$($f.LastWriteTimeUtc.ToString('yyyy-MM-ddTHH:mm:ssZ'))`t$($r.Kept)`t$($r.Size - $r.Kept)")
    }
    & $put "logs.tsv" (($rows -join "`n") + "`n")
    $zip.Dispose()
    return ,$ms.ToArray()
}
$zipBytes = $null
foreach ($cap in @(0, 2097152, 262144, 65536)) {
    $zipBytes = Build-LogZip $allLogs $gameRoot $cap $snapshot
    if ($zipBytes.Length -le 10485760) { break }
}

$stamp = (Get-Date).ToString("yyyyMMdd-HHmmss")
$localOut = Join-Path $gameRoot "Nioh3-Emergency-Report-$stamp.txt"
$zipOut = Join-Path $gameRoot "Nioh3-Emergency-Logs-$stamp.zip"
[System.IO.File]::WriteAllBytes($zipOut, $zipBytes)
Write-Host "Saved logs zip: $zipOut ($([Math]::Round($zipBytes.Length / 1MB, 1)) MB, $($allLogs.Count) logs)" -ForegroundColor Green
[System.IO.File]::WriteAllText($localOut, $snapshot, (New-Object System.Text.UTF8Encoding($false)))
Write-Host ""
Write-Host "Saved scrubbed local report: $localOut ($($snapshot.Length) chars)" -ForegroundColor Green

# Reuse existing InstallId from Nioh3EngineFix.ini if present, else generate random 32-hex
$installId = $null
if (Test-Path -LiteralPath $iniPath) {
    $m = [regex]::Match((Get-Content -LiteralPath $iniPath -Raw), "(?im)^\s*InstallId\s*=\s*([0-9a-f]{32})\b")
    if ($m.Success) { $installId = $m.Groups[1].Value.ToLower() }
}
if (-not $installId) { $installId = ([guid]::NewGuid().ToString("N")).ToLower() }

$payloadObj = [ordered]@{
    kind        = "player"
    id          = $installId
    ver         = $efVer
    via         = "keyboard"
    t           = $nowIso
    player_text = (Scrub-User $userNote)
    snapshot    = $snapshot
    event_count = 0
    events      = @()
    input_count = 0
    input       = @()
}
$jsonBody = $payloadObj | ConvertTo-Json -Depth 4 -Compress

if ($DryRun) { $dumpOut = $env:N3_DRY_DUMP; if ($dumpOut) { [System.IO.File]::WriteAllText($dumpOut, $jsonBody, (New-Object System.Text.UTF8Encoding($false))) }
    if ($env:N3_DRY_ZIP) { [System.IO.File]::WriteAllBytes($env:N3_DRY_ZIP, $zipBytes) }
    Write-Host "DRY-RUN OK: JSON payload=$($jsonBody.Length) bytes, ver=$efVer, id=$installId, logs zip $($zipBytes.Length) bytes (upload skipped)." -ForegroundColor Cyan
    Remove-Item -LiteralPath $localOut -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $zipOut -Force -ErrorAction SilentlyContinue
    exit 0
}

Write-Host "Uploading diagnostic report to https://nioh3-mod-feedback.vercel.app/api/report ..." -ForegroundColor Cyan
try {
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    $resp = Invoke-RestMethod -Uri "https://nioh3-mod-feedback.vercel.app/api/report" -Method Post -ContentType "application/json; charset=utf-8" -Body ([System.Text.Encoding]::UTF8.GetBytes($jsonBody)) -TimeoutSec 30
    Write-Host "UPLOAD SUCCESS! Server response: $($resp | ConvertTo-Json -Compress)" -ForegroundColor Green
    # the logs zip rides on the report like Mod Forge's bundle: /api/report-attach, parts of <= 4 MB, same headers
    $att = $resp.attach
    if ($att -and $att.url -and $att.token) {
        $base = [Uri]"https://nioh3-mod-feedback.vercel.app/api/report"
        $au = New-Object Uri($base, [string]$att.url)
        if ($au.Host -ne $base.Host) { throw "attachment url is on another site" }
        $partSize = 3000000
        if ($att.part_bytes) { $partSize = [int]$att.part_bytes }
        $partSize = [Math]::Min(4194304, [Math]::Max(65536, $partSize))
        $sha = -join ([Security.Cryptography.SHA256]::Create().ComputeHash($zipBytes) | ForEach-Object { $_.ToString("x2") })
        $parts = [int][Math]::Ceiling($zipBytes.Length / [double]$partSize)
        for ($i = 0; $i -lt $parts; $i++) {
            $off = $i * $partSize
            $len = [Math]::Min($partSize, $zipBytes.Length - $off)
            $chunk = New-Object byte[] $len
            [Array]::Copy($zipBytes, $off, $chunk, 0, $len)
            $h = @{ "X-Nioh3-Install" = $installId; "X-Attach-Token" = [string]$att.token; "X-Attach-Part" = "$($i + 1)/$parts"; "X-Attach-Sha256" = $sha }
            Invoke-RestMethod -Uri $au.AbsoluteUri -Method Post -ContentType "application/zip" -Headers $h -Body $chunk -TimeoutSec 60 | Out-Null
        }
        Write-Host "Logs zip uploaded ($parts part(s))." -ForegroundColor Green
    } else {
        Write-Host "The report site took the text only; please attach the logs zip by hand: $zipOut" -ForegroundColor Yellow
    }
} catch {
    Write-Host "Upload failed: $($_.Exception.Message)" -ForegroundColor Red
    Write-Host "You can still attach the saved local files: $localOut and $zipOut" -ForegroundColor Yellow
    exit 1
}
