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

# Verify what the Windows shell sees when a user opens Start or runs the EXE.
$programs = [Environment]::GetFolderPath('Programs')
$linkName = 'Smart Warehouse Desktop.lnk'
$shortcut = (New-Object -ComObject WScript.Shell).CreateShortcut((Join-Path $programs $linkName))
$installedExe = Join-Path $installed 'smartWH-desktop.exe'
if ($shortcut.TargetPath -ne $installedExe -or $shortcut.IconLocation -notmatch "^$([regex]::Escape($installedExe)),\s*0$") {
    throw "Start menu shortcut has an unexpected target or icon: $($shortcut.TargetPath), $($shortcut.IconLocation)"
}
$shellLink = (New-Object -ComObject Shell.Application).NameSpace($programs).ParseName($linkName)
if ($shellLink.ExtendedProperty('System.AppUserModel.ID') -ne '1Stankin.SmartWarehouse.Desktop') {
    throw "Start menu shortcut is missing the Smart Warehouse app ID"
}

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class WarehouseShellIcon {
    [DllImport("shell32.dll", CharSet = CharSet.Unicode)]
    public static extern uint ExtractIconEx(string file, int index, IntPtr large, IntPtr small, uint count);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern IntPtr SendMessageTimeout(IntPtr window, uint message, UIntPtr wParam,
        IntPtr lParam, uint flags, uint timeout, out UIntPtr result);
}
'@

Add-Type -AssemblyName System.Drawing
function Assert-YellowIcon([System.Drawing.Icon] $icon, [string] $source) {
    $bitmap = $icon.ToBitmap()
    try {
        $visible = 0
        $yellow = 0
        for ($y = 0; $y -lt $bitmap.Height; $y++) {
            for ($x = 0; $x -lt $bitmap.Width; $x++) {
                $pixel = $bitmap.GetPixel($x, $y)
                if ($pixel.A -lt 128) { continue }
                $visible++
                # Brand yellow #F6D000, allowing for alpha rounding by the shell.
                if ([Math]::Abs([int]$pixel.R - 246) -le 12 -and
                    [Math]::Abs([int]$pixel.G - 208) -le 12 -and $pixel.B -le 12) { $yellow++ }
            }
        }
        if ($visible -lt 1 -or $yellow -lt $visible * 0.9) {
            throw "Unexpected icon color for ${source}: $yellow of $visible visible pixels are brand yellow"
        }
    } finally {
        $bitmap.Dispose()
        $icon.Dispose()
    }
}

$setupFile = Join-Path $dist "$prefix-setup.exe"
Assert-YellowIcon ([System.Drawing.Icon]::ExtractAssociatedIcon($setupFile)) $setupFile

$env:PATH = "$env:SystemRoot/system32;$env:SystemRoot"
Remove-Item Env:QT_PLUGIN_PATH, Env:QT_QPA_PLATFORM_PLUGIN_PATH, Env:QT_ROOT_DIR, Env:QTDIR -ErrorAction SilentlyContinue
$env:QT_QPA_PLATFORM = 'windows'
foreach ($folder in @($portable, $installed)) {
    $exe = Join-Path $folder 'smartWH-desktop.exe'
    if ([WarehouseShellIcon]::ExtractIconEx($exe, -1, [IntPtr]::Zero, [IntPtr]::Zero, 0) -ne 1) {
        throw "Expected one embedded Windows icon group in $exe"
    }
    Assert-YellowIcon ([System.Drawing.Icon]::ExtractAssociatedIcon($exe)) $exe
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
        # WM_GETICON, ICON_BIG, SMTO_ABORTIFHUNG.
        $icon = [UIntPtr]::Zero
        $result = [WarehouseShellIcon]::SendMessageTimeout($app.MainWindowHandle, 0x7f, [UIntPtr]1,
            [IntPtr]::Zero, 2, 3000, [ref]$icon)
        if ($result -eq [IntPtr]::Zero -or $icon -eq [UIntPtr]::Zero) {
            throw "Running window did not return a shell icon for $exe"
        }
        $handle = [IntPtr]::new([long]$icon.ToUInt64())
        Assert-YellowIcon ([System.Drawing.Icon]::FromHandle($handle)) "running $exe"
    } finally {
        if (!$app.HasExited) { $app.Kill(); $app.WaitForExit() }
    }
}
