@echo off
setlocal
title Nioh 3 Emergency Freeze / Slow-Load Capture
powershell -NoProfile -ExecutionPolicy Bypass -Command "& ([ScriptBlock]::Create(((Get-Content -LiteralPath '%~f0' -Raw) -split ('###PS'+'_'+'START###'), 2)[1])) %*"
if not "%~1"=="--dry-run" ( echo. & pause )
exit /b %errorlevel%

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

function Scrub-User([string]$text) {
    if (-not $text) { return "" }
    $s = $text
    $u = $env:USERNAME
    if ($u -and $u.Length -ge 2) {
        $eu = [regex]::Escape($u)
        $s = [regex]::Replace($s, "(?i)([A-Z]:\\Users\\)$eu(?=[\\/`"'\s,;:)]|$)", '$1<USER>')
        $s = [regex]::Replace($s, "(?i)(/home/)$eu(?=[/`"'\s,;:)]|$)", '$1<USER>')
    }
    $s = [regex]::Replace($s, "(?i)([A-Z]:\\Users\\)[^\\/\r\n`"' \t]+", '$1<USER>')
    return $s
}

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

$efLog = Get-FileTail (Join-Path $gameRoot "Nioh3EngineFix.log") 75000
$efVer = "unknown"
if ($efLog -match "Nioh3EngineFix (\d+\.\d+\.\d+)") { $efVer = $Matches[1] }
$hbLog = Get-FileTail (Join-Path $gameRoot "Nioh3EngineFix-heartbeat.txt") 25000
$brLog = Get-FileTail (Join-Path $gameRoot "Nioh3BossRematch.log") 12000
$trLog = Get-FileTail (Join-Path $gameRoot "Nioh3Training.log") 12000
$crashLatest = Get-FileTail (Join-Path $gameRoot "Nioh3EngineFix-crash-latest.txt") 18000

$iniClean = "(not present)"
$iniPath = Join-Path $gameRoot "Nioh3EngineFix.ini"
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
[void]$sb.AppendLine("-- Nioh3BossRematch.log --")
[void]$sb.AppendLine($brLog)
[void]$sb.AppendLine("")
[void]$sb.AppendLine("-- Nioh3Training.log --")
[void]$sb.AppendLine($trLog)
[void]$sb.AppendLine("")
[void]$sb.AppendLine("-- Nioh3EngineFix-crash-latest.txt --")
[void]$sb.AppendLine($crashLatest)
[void]$sb.AppendLine("")
[void]$sb.AppendLine("-- Nioh3EngineFix.ini (active keys) --")
[void]$sb.AppendLine($iniClean)

$snapshot = Scrub-User $sb.ToString()
if ($snapshot.Length -gt 215000) {
    $snapshot = $snapshot.Substring(0, 214900) + "`r`n...(trimmed to fit 220 KB)"
}

$stamp = (Get-Date).ToString("yyyyMMdd-HHmmss")
$localOut = Join-Path $gameRoot "Nioh3-Emergency-Report-$stamp.txt"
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
    Write-Host "DRY-RUN OK: JSON payload=$($jsonBody.Length) bytes, ver=$efVer, id=$installId (upload skipped)." -ForegroundColor Cyan
    Remove-Item -LiteralPath $localOut -Force -ErrorAction SilentlyContinue
    exit 0
}

Write-Host "Uploading diagnostic report to https://nioh3-mod-feedback.vercel.app/api/report ..." -ForegroundColor Cyan
try {
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    $resp = Invoke-RestMethod -Uri "https://nioh3-mod-feedback.vercel.app/api/report" -Method Post -ContentType "application/json; charset=utf-8" -Body ([System.Text.Encoding]::UTF8.GetBytes($jsonBody)) -TimeoutSec 30
    Write-Host "UPLOAD SUCCESS! Server response: $($resp | ConvertTo-Json -Compress)" -ForegroundColor Green
} catch {
    Write-Host "Upload failed: $($_.Exception.Message)" -ForegroundColor Red
    Write-Host "You can still attach the saved local file: $localOut" -ForegroundColor Yellow
    exit 1
}
