[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [ValidatePattern('^v?\d+\.\d+\.\d+(?:-[a-zA-Z0-9.-]+)?$')]
    [string] $Version,
    [switch] $CheckFonts
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$Version = $Version.TrimStart('v')
$root = (Resolve-Path "$PSScriptRoot/../..").Path
$stage = Join-Path $root 'build/windows-package'
$dist = Join-Path $root 'build/dist'
$prefix = "smartWH-desktop-$Version-windows-x64"
New-Item $stage -ItemType Directory -ErrorAction Stop | Out-Null
New-Item $dist -ItemType Directory -Force | Out-Null
Copy-Item "$root/build/Release/smartWH-desktop.exe" $stage

$deploy = (Get-Command windeployqt.exe).Source
& $deploy --release --no-compiler-runtime --no-opengl-sw --no-system-d3d-compiler --no-system-dxc-compiler --exclude-plugins qpdf --translations ru --dir $stage "$stage/smartWH-desktop.exe"
# The application loads qtbase_ru.qm by its original Qt name.
Copy-Item "$env:QT_ROOT_DIR/translations/qtbase_ru.qm" "$stage/translations/" -Force
@('[Paths]', 'Prefix=.') | Set-Content "$stage/qt.conf" -Encoding ascii

# Deploy the redistributable release CRT app-locally for standalone ZIP and per-user setup.
$vswhere = "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe"
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$crt = Get-ChildItem "$vs/VC/Redist/MSVC/*/x64/Microsoft.VC143.CRT" -Directory |
    Sort-Object { [version]$_.Parent.Parent.Name } -Descending | Select-Object -First 1
if (!$crt) { throw 'MSVC x64 redistributable CRT not installed' }
Copy-Item "$($crt.FullName)/*.dll" $stage

$licenses = New-Item "$stage/licenses" -ItemType Directory
Copy-Item "$root/packaging/licenses/*" $licenses.FullName
Copy-Item "$root/LICENSE" $licenses.FullName
Copy-Item "$root/assets/tabler/LICENSE" "$licenses/Tabler-LICENSE.txt"
python "$PSScriptRoot/qt_notices.py" "$licenses/Qt-6.8.3-notices.zip"

Compress-Archive -Path "$stage/*" -DestinationPath "$dist/$prefix-portable.zip"
$iscc = "${env:ProgramFiles(x86)}/Inno Setup 6/ISCC.exe"
& $iscc "/DAppVersion=$Version" "/DOutputBase=$prefix-setup" "/DStageDir=$stage" "/DDistDir=$dist" "$PSScriptRoot/installer.iss"

# Verify both distributions outside the Qt SDK and compiler environment.
$testRoot = Join-Path ([System.IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString())
$portable = Join-Path $testRoot 'portable'
$installed = Join-Path $testRoot 'installed'
Expand-Archive "$dist/$prefix-portable.zip" $portable
$setup = Start-Process "$dist/$prefix-setup.exe" -ArgumentList @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', "/DIR=`"$installed`"") -PassThru -Wait
if ($setup.ExitCode -ne 0) { throw "Setup failed: $($setup.ExitCode)" }

$env:PATH = "$env:SystemRoot/system32;$env:SystemRoot"
Remove-Item Env:QT_PLUGIN_PATH, Env:QT_QPA_PLATFORM_PLUGIN_PATH, Env:QT_ROOT_DIR, Env:QTDIR -ErrorAction SilentlyContinue
$env:QT_QPA_PLATFORM = 'windows'
foreach ($folder in @($portable, $installed)) {
    if ($CheckFonts) {
        foreach ($scale in @('1', '1.5')) {
            $env:QT_SCALE_FACTOR = $scale
            $screens = New-Item "$root/build/font-screens/$(Split-Path $folder -Leaf)-$scale" -ItemType Directory -Force
            $env:SMARTWH_FONT_SCREENSHOT_DIR = $screens.FullName
            $probe = Start-Process "$folder/smartWH-desktop.exe" -ArgumentList '--check-fonts' -WorkingDirectory $folder -PassThru
            if (!$probe.WaitForExit(30000)) {
                $probe.Kill()
                throw "Font check timed out for $folder at scale $scale"
            }
            if ($probe.ExitCode -ne 0) { throw "Font check failed for $folder at scale $scale (exit $($probe.ExitCode))" }
        }
        Remove-Item Env:SMARTWH_FONT_SCREENSHOT_DIR, Env:QT_SCALE_FACTOR
    }
    $app = Start-Process "$folder/smartWH-desktop.exe" -WorkingDirectory $folder -PassThru
    try {
        $deadline = (Get-Date).AddSeconds(30)
        do {
            Start-Sleep -Milliseconds 250
            $app.Refresh()
            if ($app.HasExited) { throw "Application exited on startup: $($app.ExitCode)" }
        } until ($app.MainWindowTitle -like 'Smart Warehouse*' -or (Get-Date) -ge $deadline)
        if ($app.MainWindowTitle -notlike 'Smart Warehouse*') { throw "No application window from $folder" }
    } finally {
        if (!$app.HasExited) { $app.Kill(); $app.WaitForExit() }
    }
}
