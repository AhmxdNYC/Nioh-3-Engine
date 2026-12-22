# Builds dist/Nioh3-Setup.exe with the given full-install zip embedded (human #60944).
#   powershell -ExecutionPolicy Bypass -File tools/setup/build-setup.ps1 -Zip Nioh3-1.7.90-full-install.zip
# -Incremental (tools/fastrel): keep PyInstaller's analysis cache from the last build (no --clean); only the payload and
#   version change between releases, so only the archive is rebuilt. The clean-folder launch gate below runs either way.
param([Parameter(Mandatory = $true)][string]$Zip, [string]$Python = '', [switch]$Incremental)
$ErrorActionPreference = 'Stop'
$Zip = (Resolve-Path -LiteralPath $Zip).Path
Set-Location $PSScriptRoot
$repo = (Resolve-Path ..\..).Path
& py -3 -I "$repo/release/full_install_zip.py" check $Zip
if ($LASTEXITCODE -ne 0) { throw 'Payload is not a complete full-install zip' }
if ($Zip -like '*-linux.zip') { throw 'REFUSED: this zip is for Linux; the Setup for Windows needs the full-install zip' }
if (!$Python) {
    $Python = Join-Path $PSScriptRoot '.venv-build/Scripts/python.exe'
    if (!(Test-Path -LiteralPath $Python)) {
        py -m venv .venv-build
        if ($LASTEXITCODE -ne 0) { throw 'Build venv creation failed' }
        & $Python -m pip install 'pyinstaller==6.16.0'
        if ($LASTEXITCODE -ne 0) { throw 'PyInstaller installation failed' }
    }
}
$stage = Join-Path $PSScriptRoot 'stage'
New-Item -ItemType Directory -Force $stage | Out-Null
Copy-Item -LiteralPath $Zip (Join-Path $stage 'payload.zip') -Force
$version = [regex]::Match([IO.Path]::GetFileName($Zip), '\d+\.\d+\.\d+').Value
Set-Content -LiteralPath (Join-Path $stage 'version.txt') -Value $version -Encoding ascii
# setup.py imports install_mod + updater; name them explicitly (#187316: v1.8.97 shipped without updater).
foreach ($m in "$repo/release/install_mod.py", "$repo/release/engine_layout.py", "$repo/release/clean_install.py", "$repo/tools/updater/updater.py") {
    if (!(Test-Path -LiteralPath $m)) { throw "Missing $m; run this from a full checkout" }
}
$clean = @('--clean'); if ($Incremental) { $clean = @() }
& $Python -m PyInstaller @clean --noconfirm --onefile --console --name Nioh3-Setup `
    --paths "$repo/release" --paths "$repo/tools/updater" `
    --hidden-import install_mod --hidden-import engine_layout --hidden-import clean_install --hidden-import updater `
    --add-data "$stage/payload.zip;." --add-data "$stage/version.txt;." setup.py
if ($LASTEXITCODE -ne 0) { throw 'Setup executable build failed' }
# Gate: run the built exe in an empty temp folder with no repo on the path (imports + payload).
& py -3 -I "$PSScriptRoot/smoke_artifacts.py" "$PSScriptRoot/dist/Nioh3-Setup.exe"
if ($LASTEXITCODE -ne 0) { throw 'Built Nioh3-Setup.exe fails its clean-folder launch check; do not ship it' }
Write-Host "Ready: $PSScriptRoot/dist/Nioh3-Setup.exe ($version)"
