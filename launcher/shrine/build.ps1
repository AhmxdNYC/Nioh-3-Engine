param([switch]$Verify, [string]$OutDir = (Join-Path $PSScriptRoot 'out'))
$ErrorActionPreference = 'Stop'
$fx = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319'
$csc = Join-Path $fx 'csc.exe'
if (-not (Test-Path $csc)) { throw "csc.exe missing: $csc" }
# The mods' settings catalog is taken from where it is written, no copy of it is kept here.
$catalog = Join-Path $PSScriptRoot '..\..\mod\settings\catalog.json'
$out = [IO.Directory]::CreateDirectory($OutDir).FullName
$refs = @(
    'WPF\PresentationFramework.dll',
    'WPF\PresentationCore.dll',
    'WPF\WindowsBase.dll',
    'System.Xaml.dll',
    'System.Web.Extensions.dll',
    'System.Windows.Forms.dll',
    'System.IO.Compression.dll',
    'System.IO.Compression.FileSystem.dll'
) | ForEach-Object { '/r:' + (Join-Path $fx $_) }
$proof = Join-Path $PSScriptRoot 'proof'
New-Item -ItemType Directory -Force -Path $proof | Out-Null
$shot = Join-Path $proof 'shrine-ui.png'
$log = Join-Path $proof 'selftest.log'
$live = 'C:\Program Files (x86)\Steam\steamapps\common\Nioh3'
$names = @('Nioh3.exe') + @(Get-ChildItem -Path (Join-Path $live 'Nioh3*.asi') -ErrorAction SilentlyContinue | ForEach-Object { $_.Name })
$before = @{}
foreach ($name in $names) {
    $path = Join-Path $live $name
    if (Test-Path -LiteralPath $path) { $before[$name] = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash }
}
Push-Location $PSScriptRoot
try {
    # what we ship (names, folders, first texts) comes from the mods' manifests, at every build
    $shipped = Join-Path $proof 'ShippedMods.g.cs'
    & py -I ..\..\release\gen_modules.py --forge-cs $shipped
    if ($LASTEXITCODE) { throw 'The list of our mods could not be made (release\gen_modules.py).' }
    Copy-Item -Force clash.py, modcoexist.py $out
    & $csc /nologo /optimize+ /target:winexe /win32manifest:app.manifest /win32icon:shrine.ico "/out:$out\Nioh3ModForge.exe" @refs /resource:Window.xaml,Shrine.Window.xaml /resource:$catalog,Shrine.catalog.json /resource:rules.json,Shrine.rules.json /resource:armor_models.tsv.gz,Shrine.armor_models.tsv.gz /resource:outfit_targets.tsv,Shrine.outfit_targets.tsv /resource:shrine.ico,Shrine.shrine.ico /resource:sidebar-art.jpg,Shrine.sidebar-art.jpg /resource:proof\icon-preview.png,Shrine.icon.png ..\forge-core\ForgePath.cs ..\forge-core\Platform.cs ..\forge-core\PlatformWindows.cs ..\forge-core\PlatformLinux.cs ..\forge-core\PlatformDesktop.cs ..\forge-core\AtomicIo.cs Theme.cs ..\forge-core\ModCatalog.cs $shipped ..\forge-core\EngineLayout.cs ..\forge-core\ConfigFormats.cs ..\forge-core\ForgeAudio.cs ..\forge-core\ActivityLog.cs ..\forge-core\ManifestHotkeys.cs ..\forge-core\Library.cs ..\forge-core\DropImport.cs ..\forge-core\DroppedContents.cs ..\forge-core\TrialFiles.cs ..\forge-core\PackFiles.cs ..\forge-core\ArchiveTools.cs ..\forge-core\RarFile.cs ..\forge-core\RdbSkins.cs ..\forge-core\AudioMods.cs ..\forge-core\BodyPartMasks.cs ..\forge-core\BodyRegions.cs ..\forge-core\BodyPlan.cs ..\forge-core\OutfitWardrobe.cs ..\forge-core\Names.cs ..\forge-core\Arrangement.cs ..\forge-core\Clash.cs ..\forge-core\ModCompat.cs ..\forge-core\SettingKinds.cs ..\forge-core\SettingsCatalog.cs ..\forge-core\Colors.cs ..\forge-core\Settings.cs ..\forge-core\Keybinds.cs ..\forge-core\Profiles.cs ..\forge-core\DiagnosticsBundle.cs ..\forge-core\VanillaLaunch.cs ..\forge-core\ReportSender.cs ..\forge-core\SaveFile.cs ..\forge-core\SaveSnapshots.cs ..\forge-core\SaveLibrary.cs ..\forge-core\SaveImport.cs ..\forge-core\SelfUpdate.cs ..\forge-core\UpdateCheck.cs ..\forge-core\ForgeFolders.cs ..\forge-core\LaunchWith.cs ..\forge-core\LaunchLinux.cs ..\forge-core\ModDeps.cs ..\forge-core\ReportIndex.cs ..\forge-core\ForgeReport.cs ..\forge-core\ModFacts.cs ..\forge-core\OutfitOverlay.cs ..\forge-core\OutfitMesh.cs ..\forge-core\OutfitWeights.cs ..\forge-core\ShareCode.cs ..\forge-core\OutfitCode.cs ..\forge-core\OutfitSets.cs ..\forge-core\OutfitAtlas.cs ..\forge-core\OutfitFit.cs ..\forge-core\OutfitOrigin.cs ..\forge-core\OutfitTargets.cs ..\forge-core\OutfitSwing.cs ..\forge-core\BlockCodec.cs ..\forge-core\DdsFile.cs ..\forge-core\G1mFile.cs ..\forge-core\G1tFile.cs ..\forge-core\GamePackage.cs ..\forge-core\Nioh2Mod.cs ..\forge-core\Nioh2Convert.cs ..\forge-core\Nioh2Import.cs ..\forge-core\OldBake.cs ..\forge-core\ViewTypes.cs ..\forge-core\ViewSession.cs ..\forge-core\ViewPage.cs ..\forge-core\ViewSettings.cs ..\forge-core\ViewHotkeys.cs ..\forge-core\ViewModRows.cs ..\forge-core\ViewMods.cs ..\forge-core\ViewModActions.cs ..\forge-core\ViewModMenus.cs ..\forge-core\ViewOutfitCodes.cs ..\forge-core\ViewModDetails.cs ..\forge-core\UninstallPlan.cs ..\forge-core\UninstallSystem.cs ..\forge-core\Uninstall.cs ..\forge-core\ViewUninstall.cs ..\forge-core\ForgeStart.cs ..\forge-core\ViewReport.cs ..\forge-core\ViewUpdates.cs ..\forge-core\FreezeCapture.cs ..\forge-core\ViewTools.cs ..\forge-core\ViewSaves.cs ..\forge-core\ViewFolders.cs ..\forge-core\ViewShell.cs LaunchWatch.cs ..\forge-core\GameButton.cs LaunchWithView.cs UpdatePromptView.cs App.cs ModsView.cs ModsList.cs Reveal.cs OutfitBodyView.cs SettingsView.cs KeybindsView.cs SavesView.cs ToolsView.cs ..\forge-core\GameClose.cs ..\forge-core-tests\Checks.cs ..\forge-core-tests\ImportTests.cs ..\forge-core-tests\SkillModTests.cs ..\forge-core-tests\LayoutTests.cs ..\forge-core-tests\SettingsTests.cs ..\forge-core-tests\KeybindStoreTests.cs ..\forge-core-tests\ToolsTests.cs ..\forge-core-tests\LaunchWithTests.cs ..\forge-core-tests\PrefsTests.cs ..\forge-core-tests\OurModsTests.cs ..\forge-core-tests\BodyTests.cs ..\forge-core-tests\ReportTests.cs ..\forge-core-tests\MadeUpFiles.cs ..\forge-core-tests\OldWindowTests.cs ..\forge-core-tests\PlatformTests.cs ..\forge-core-tests\KeybindTests.cs ..\forge-core-tests\ManifestHotkeyTests.cs ..\forge-core-tests\ModsPageTests.cs ..\forge-core-tests\PageTests.cs ..\forge-core-tests\SettingKindTests.cs ..\forge-core-tests\ShellTests.cs ..\forge-core-tests\MorePageTests.cs ..\forge-core-tests\OutfitCodeTests.cs ..\forge-core-tests\GameButtonTests.cs ..\forge-core-tests\JsonTests.cs ..\forge-core-tests\ArchiveTests.cs ..\forge-core-tests\SelfUpdateTests.cs ..\forge-core-tests\LeavingTests.cs ..\forge-core-tests\ProfileTests.cs ..\forge-core-tests\PackTests.cs ..\forge-core-tests\GroupTests.cs ..\forge-core-tests\ToolTests.cs ..\forge-core-tests\OutfitTests.cs ..\forge-core-tests\AudioModTests.cs ..\forge-core-tests\Nioh2Tests.cs ..\forge-core-tests\UninstallTests.cs ..\forge-core-tests\SaveTests.cs ..\forge-core-tests\SaveCopyTests.cs ..\forge-core-tests\SaveLibraryTests.cs ..\forge-core-tests\SmallUpdateTests.cs Selftest.cs Program.cs
    if ($LASTEXITCODE) { throw 'Launcher compilation failed.' }
    $exeHash = (Get-FileHash -LiteralPath (Join-Path $out 'Nioh3ModForge.exe') -Algorithm SHA256).Hash
    Write-Output ("EXE " + $exeHash)
    if ($Verify) {
        $proc = Start-Process -FilePath (Join-Path $out 'Nioh3ModForge.exe') -ArgumentList @('--selftest', '--shot', $shot, '--log', $log) -Wait -PassThru
        if ($proc.ExitCode -ne 0) {
            if (Test-Path -LiteralPath $log) { Get-Content -LiteralPath $log }
            throw ("Launcher verification failed, exit " + $proc.ExitCode)
        }
        foreach ($name in $before.Keys) {
            $path = Join-Path $live $name
            $after = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
            if ($after -ne $before[$name]) { throw "Live file changed: $name" }
        }
        Write-Output 'LIVE files unchanged'
        Get-Content -LiteralPath $log
    }
} finally { Pop-Location }
