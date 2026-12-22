$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$python = Join-Path $PSScriptRoot '.venv-build/Scripts/python.exe'
if (!(Test-Path -LiteralPath $python)) {
    py -m venv .venv-build
    if ($LASTEXITCODE -ne 0) { throw 'Build venv creation failed' }
}
& $python -m pip install 'pyinstaller==6.16.0'
if ($LASTEXITCODE -ne 0) { throw 'PyInstaller installation failed' }
# updater.py reads the layout-2 tables from release/install_mod.py (#197332): bundle it explicitly.
& $python -m PyInstaller --clean --noconfirm --onefile --console --name Nioh3Updater --paths ../../release --hidden-import install_mod --hidden-import engine_layout updater.py
if ($LASTEXITCODE -ne 0) { throw 'Updater executable build failed' }
# Gate (#187316): run the built exe in an empty temp folder with no repo on the path.
& py -3 -I "$PSScriptRoot/../setup/smoke_artifacts.py" "$PSScriptRoot/dist/Nioh3Updater.exe"
if ($LASTEXITCODE -ne 0) { throw 'Built Nioh3Updater.exe fails its clean-folder launch check; do not ship it' }
Write-Host "Ready: $PSScriptRoot/dist/Nioh3Updater.exe"
