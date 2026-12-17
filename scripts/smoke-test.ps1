[CmdletBinding()]
param(
    [ValidateSet('d3d12','vulkan')][string]$Backend = 'd3d12',
    [ValidateRange(10,600)][int]$Seconds = 45,
    [switch]$CopyProfile,
    [switch]$UseLauncherConfig,
    [switch]$CaptureWindow,
    [switch]$CaptureMenuSteps,
    [ValidateRange(0,1000)][int]$FrameLimit,
    [ValidateRange(320,16384)][int]$WindowWidth,
    [ValidateRange(240,16384)][int]$WindowHeight,
    [ValidateRange(1,8)][int]$RenderScale,
    [ValidateSet(30,60,120)][int]$GuestRefresh,
    [switch]$ForceWindowed,
    [switch]$NativeMenuSelfTest,
    [switch]$NativeMenuTrace,
    [switch]$CompatibilityTrace,
    [switch]$FrameTelemetry,
    [switch]$InputTrace,
    [ValidatePattern('^\d{1,3}:[0-9a-fA-F]{1,4}(,\d{1,3}:[0-9a-fA-F]{1,4})*$')][string]$NativeMenuPad,
    [ValidateSet('Return','Space','Backspace','Up','Down','Left','Right','W','A','S','D','R','T','Escape','Wait')][string[]]$MenuKeys = @(),
    [ValidateRange(0,300)][int]$MenuStartDelaySeconds = 35,
    [ValidateRange(0,10000)][int]$ShutdownTimeoutMs = 2000
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$binary = Join-Path $root 'out/build/win-amd64/Release/DriverSFRecomp.exe'
$assets = Join-Path $root 'assets'
$stamp = Join-Path (Split-Path -Parent $binary) 'input-sha256.txt'
if (!(Test-Path -LiteralPath $binary -PathType Leaf) -or !(Test-Path -LiteralPath $stamp -PathType Leaf)) { throw 'Build the fingerprinted Release executable first.' }
$hash = (Get-FileHash -LiteralPath (Join-Path $assets 'default.xex') -Algorithm SHA256).Hash
if ($hash -ne (Get-Content -LiteralPath $stamp -Raw).Trim()) { throw 'The game executable does not match this build.' }
if (Get-Process DriverSFRecomp -ErrorAction SilentlyContinue) { throw 'Close the existing game process before running the smoke test.' }
$tag = 'smoke-' + $Backend + '-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff')
$run = Join-Path $root "logs/$tag"
$profile = Join-Path $run 'profile'
$config = Join-Path $run 'test.toml'
$stdout = Join-Path $run 'stdout.log'
$stderr = Join-Path $run 'stderr.log'
New-Item -ItemType Directory -Path $profile -Force | Out-Null
if ($CopyProfile) {
    $source = Join-Path $root 'profile'
    if (!(Test-Path -LiteralPath $source -PathType Container)) { throw 'No persistent profile is available to copy.' }
    Get-ChildItem -LiteralPath $source -Force | Copy-Item -Destination $profile -Recurse -Force
}
if ($UseLauncherConfig) {
    $original = Join-Path $root 'config/game.toml'
    $text = [IO.File]::ReadAllText($original)
    [IO.File]::WriteAllText($config,$text,[Text.UTF8Encoding]::new($false))
} else {
@('[gpu]',('driver = "' + $Backend + '"'),'[ui]','fullscreen = false','window_width = 1280','window_height = 720','[hid]','mnk_mode = true','keybind_right_trigger = "W"','keybind_left_trigger = "S"','keybind_lstick_up = "R"','keybind_lstick_down = "T"') | Set-Content -LiteralPath $config -Encoding ascii
}
# Override only the isolated smoke configuration. Match exact table and key names.
function Set-SmokeTomlValue([string]$Text, [string]$Table, [string]$Key, [string]$Value) {
    $header = '(?m)^\[' + [regex]::Escape($Table) + '\][ \t]*(?:#.*)?$'
    $section = [regex]::Match($Text, $header)
    if (!$section.Success) { return $Text.TrimEnd() + "`n`n[$Table]`n$Key = $Value`n" }
    $bodyStart = $section.Index + $section.Length
    $body = $Text.Substring($bodyStart)
    $next = [regex]::Match($body, '(?m)^\[')
    $bodyLength = if ($next.Success) { $next.Index } else { $body.Length }
    $body = $body.Substring(0,$bodyLength)
    $pattern = '(?m)^[ \t]*' + [regex]::Escape($Key) + '[ \t]*=.*$'
    if ([regex]::IsMatch($body,$pattern)) { $body = [regex]::Replace($body,$pattern,"$Key = $Value") }
    else { $body = $body.TrimEnd() + "`n$Key = $Value`n`n" }
    return $Text.Substring(0,$bodyStart) + $body + $Text.Substring($bodyStart+$bodyLength)
}
$text = [IO.File]::ReadAllText($config).Replace("`r`n","`n")
$text = Set-SmokeTomlValue $text 'gpu' 'driver' ('"'+$Backend+'"')
$overrides = [ordered]@{}
foreach ($item in @(@('FrameLimit','gpu','frame_limit'),@('WindowWidth','ui','window_width'),@('WindowHeight','ui','window_height'),@('RenderScale','gpu','resolution_scale_x'),@('RenderScale','gpu','resolution_scale_y'),@('GuestRefresh','ui','video_mode_refresh_rate'))) {
    if ($PSBoundParameters.ContainsKey($item[0])) {
        $value = $PSBoundParameters[$item[0]]
        $text = Set-SmokeTomlValue $text $item[1] $item[2] ([string]$value)
        $overrides[($item[1]+'.'+$item[2])] = $value
    }
}
if ($ForceWindowed) {
    foreach ($key in @('fullscreen','fullscreen_exclusive')) {
        $text = Set-SmokeTomlValue $text 'ui' $key 'false'
        $overrides[('ui.'+$key)] = $false
    }
}
[IO.File]::WriteAllText($config,$text,[Text.UTF8Encoding]::new($false))
$process = $null
$responsive = $false
$window = ''
$closeRequested = $false
$forced = $false
$exitCode = $null
$capturePath = $null
$captureError = $null
if ($CaptureWindow -or $CaptureMenuSteps -or $MenuKeys.Count) {
    Add-Type -AssemblyName System.Drawing
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class DriverSFSmokeWindow {
    [StructLayout(LayoutKind.Sequential)] public struct Rect { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hwnd, out Rect rect);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr hwnd, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
}
'@
}
function Save-SmokeWindowCapture([IntPtr]$Window,[string]$Path) {
    $rect = New-Object DriverSFSmokeWindow+Rect
    if (![DriverSFSmokeWindow]::GetWindowRect($Window,[ref]$rect)) { throw 'Window bounds unavailable.' }
    $width=$rect.Right-$rect.Left; $height=$rect.Bottom-$rect.Top
    if ($width -le 0 -or $height -le 0 -or $width -gt 16384 -or $height -gt 16384) { throw 'Invalid capture dimensions.' }
    $bitmap=New-Object Drawing.Bitmap($width,$height)
    try {
        $graphics=[Drawing.Graphics]::FromImage($bitmap)
        try {
            $dc=$graphics.GetHdc()
            try {$captured=[DriverSFSmokeWindow]::PrintWindow($Window,$dc,2)} finally {$graphics.ReleaseHdc($dc)}
            if (!$captured) {throw 'PrintWindow failed.'}
            $bitmap.Save($Path,[Drawing.Imaging.ImageFormat]::Png)
        } finally {$graphics.Dispose()}
    } finally {$bitmap.Dispose()}
    return @{width=$width;height=$height}
}
function Save-SmokeMenuStep([string]$Key) {
    if (!$CaptureMenuSteps) {return}
    $process.Refresh()
    if ($process.HasExited -or $process.MainWindowHandle -eq [IntPtr]::Zero) {return}
    $path=Join-Path $run ('menu-{0:D2}-{1}.png' -f $menuCaptures.Count,$Key)
    try {
        $dimensions=Save-SmokeWindowCapture $process.MainWindowHandle $path
        $menuCaptures.Add([ordered]@{key=$Key;path=$path;dimensions=$dimensions;error=$null})
    } catch {$menuCaptures.Add([ordered]@{key=$Key;path=$null;dimensions=$null;error=$_.Exception.Message})}
}
$menuInputSent = @()
$menuInputAbort = $null
$menuCaptures = [System.Collections.Generic.List[object]]::new()
$processSamples = [System.Collections.Generic.List[object]]::new()
$captureDimensions = $null
try {
    $previousSelfTest = $env:DRIVERSF_NATIVE_MENU_SELFTEST
    $previousTrace = $env:DRIVERSF_NATIVE_MENU_TRACE
    $previousPad = $env:DRIVERSF_SMOKE_PAD
    $previousCompat = $env:DRIVERSF_COMPAT_TRACE
    $previousTelemetry = $env:DRIVERSF_FRAME_TELEMETRY
    $previousInputTrace = $env:DRIVERSF_INPUT_TRACE
    try {
        if ($NativeMenuSelfTest) { $env:DRIVERSF_NATIVE_MENU_SELFTEST = '1' }
        if ($CompatibilityTrace) { $env:DRIVERSF_COMPAT_TRACE = '1' }
        if ($FrameTelemetry) { $env:DRIVERSF_FRAME_TELEMETRY = '1' }
        if ($InputTrace) { $env:DRIVERSF_INPUT_TRACE = '1' }
        if ($NativeMenuTrace) { $env:DRIVERSF_NATIVE_MENU_TRACE = '1' }
        if ($NativeMenuPad) { $env:DRIVERSF_SMOKE_PAD = $NativeMenuPad }
        $process = Start-Process -FilePath $binary -ArgumentList @('--title.game_root="'+$assets+'"','--app.config_file="'+$config+'"','--app.user_root="'+$profile+'"','--app.log_root="'+$run+'"','--log.file_name=runtime','--log.categories.filesystem=debug',"--runtime.terminate_timeout_ms=$ShutdownTimeoutMs") -WorkingDirectory (Split-Path -Parent $binary) -RedirectStandardOutput $stdout -RedirectStandardError $stderr -PassThru
    } finally {
        $env:DRIVERSF_NATIVE_MENU_SELFTEST = $previousSelfTest
        $env:DRIVERSF_NATIVE_MENU_TRACE = $previousTrace
        $env:DRIVERSF_SMOKE_PAD = $previousPad
        $env:DRIVERSF_COMPAT_TRACE = $previousCompat
        $env:DRIVERSF_FRAME_TELEMETRY = $previousTelemetry
        $env:DRIVERSF_INPUT_TRACE = $previousInputTrace
    }
    # Keep the native process handle open so ExitCode survives process exit.
    $null = $process.Handle
    Write-Host "Smoke test PID $($process.Id), evidence: $run"
    $deadline = [DateTime]::UtcNow.AddSeconds($Seconds)
    if ($MenuKeys.Count) {
        [void]$process.WaitForExit([Math]::Min($Seconds,$MenuStartDelaySeconds) * 1000)
        $virtualKeys = @{Return=0x0D; Space=0x20; Backspace=0x08; Up=0x26; Down=0x28; Left=0x25; Right=0x27; W=0x57; A=0x41; S=0x53; D=0x44; R=0x52; T=0x54; Escape=0x1B}
        Save-SmokeMenuStep Initial
        foreach ($key in $MenuKeys) {
            $process.Refresh()
            if ($process.HasExited -or [DateTime]::UtcNow -ge $deadline) { $menuInputAbort = "Process exited or observation deadline reached before $key"; break }
            if ($key -eq 'Wait') { Start-Sleep -Seconds 2; Save-SmokeMenuStep Wait; continue }
            $hwnd = $process.MainWindowHandle
            if ($hwnd -eq [IntPtr]::Zero) { $menuInputAbort = "Game window unavailable before $key"; break }
            [void][DriverSFSmokeWindow]::SetForegroundWindow($hwnd)
            Start-Sleep -Milliseconds 150
            if ([DriverSFSmokeWindow]::GetForegroundWindow() -ne $hwnd) { $menuInputAbort = "Game did not acquire foreground before $key"; break }
            $vk = [byte]$virtualKeys[$key]
            [DriverSFSmokeWindow]::keybd_event($vk,0,0,[UIntPtr]::Zero)
            try { Start-Sleep -Milliseconds 150 }
            finally { [DriverSFSmokeWindow]::keybd_event($vk,0,2,[UIntPtr]::Zero) }
            $menuInputSent += $key
            Start-Sleep -Milliseconds 900
            Save-SmokeMenuStep $key
        }
    }
    while ([DateTime]::UtcNow -lt $deadline) {
        $process.Refresh()
        if ($process.HasExited) { break }
        try {
            $processSamples.Add([ordered]@{elapsedSeconds=[Math]::Round($Seconds-($deadline-[DateTime]::UtcNow).TotalSeconds,3); cpuSeconds=[Math]::Round($process.TotalProcessorTime.TotalSeconds,3); workingSetBytes=$process.WorkingSet64; privateBytes=$process.PrivateMemorySize64; threadCount=$process.Threads.Count})
        } catch [System.InvalidOperationException] { break }
        [void]$process.WaitForExit([int][Math]::Min(1000,[Math]::Max(0,($deadline-[DateTime]::UtcNow).TotalMilliseconds)))
    }
    $process.Refresh()
    if (!$process.HasExited) {
        $window = $process.MainWindowTitle
        $responsive = ($process.MainWindowHandle -ne [IntPtr]::Zero -and $process.Responding)
        if ($CaptureWindow -and $responsive) {
            try {
                $capturePath=Join-Path $run 'window.png'
                $captureDimensions=Save-SmokeWindowCapture $process.MainWindowHandle $capturePath
            } catch { $capturePath = $null; $captureError = $_.Exception.Message }
        }
    }
} finally {
    if ($null -ne $process) {
        $process.Refresh()
        if (!$process.HasExited) {
            $closeRequested = $process.CloseMainWindow()
            if (!$process.WaitForExit(15000)) {
                $forced = $true
                $process.Kill()
                $process.WaitForExit()
            }
        }
        try { $exitCode = $process.ExitCode } catch { }
        $process.Dispose()
    }
}
$lines = if (Test-Path -LiteralPath $stdout -PathType Leaf) { [IO.File]::ReadAllLines($stdout) } else { @() }
$backendPattern = if ($Backend -eq 'd3d12') { 'module ''rexgpu-xenos-d3d12'' loaded' } else { 'module ''rexgpu-xenos-vulkan'' loaded' }
$loaded = [bool]($lines -match $backendPattern)
$adapter = @($lines -match 'DXGI adapter:|Vulkan device ''') | Select-Object -First 1
$shutdownErrors = @($lines -match 'still running after \d+ ms|indirect buffer failed to execute a packet')
$frameSamples = @(foreach ($line in $lines) {
    if ($line -match 'Frame telemetry: elapsed_ms=(\d+) title_frames=(\d+) fps=([\d.]+) frame_ms=([\d.]+)') {
        [ordered]@{elapsedMs=[long]$Matches[1]; titleFrames=[long]$Matches[2]; fps=[double]::Parse($Matches[3],[Globalization.CultureInfo]::InvariantCulture); frameMs=[double]::Parse($Matches[4],[Globalization.CultureInfo]::InvariantCulture)}
    }
})
$frameTelemetryPassed = ($frameSamples.Count -ge 2 -and @($frameSamples | Where-Object {$_.titleFrames -gt 0}).Count -gt 0)
$result = [ordered]@{
    timestamp = (Get-Date -Format o); backend = $Backend; inputSha256 = $hash
    copiedProfile = [bool]$CopyProfile; launcherConfig = [bool]$UseLauncherConfig; observationSeconds = $Seconds
    configOverrides = $overrides
    backendLoaded = $loaded; adapterLog = $adapter; responsiveWindow = $responsive; windowTitle = $window
    closeRequested = $closeRequested; forcedTermination = $forced; exitCode = $exitCode
    processSamples = @($processSamples.ToArray()); captureDimensions = $captureDimensions
    capturePath = $capturePath; captureError = $captureError; shutdownTimeoutMs = $ShutdownTimeoutMs
    shutdownWarnings = $shutdownErrors; cleanShutdown = ($closeRequested -and !$forced -and $null -ne $exitCode -and $exitCode -eq 0 -and $shutdownErrors.Count -eq 0)
    bootSmokePassed = ($loaded -and $responsive -and !$forced -and ($null -eq $exitCode -or $exitCode -eq 0))
    gameplayVerified = $false; evidenceDirectory = $run
    nativeMenuSelfTestRequested = [bool]$NativeMenuSelfTest
    nativeMenuSelfTestPassed = [bool]($lines -match 'NativeMenu self-test: passed')
    nativeMenuTraceRequested = [bool]$NativeMenuTrace
    nativeMenuTraceCount = @($lines -match 'NativeMenu trace:').Count
    nativeMenuPages = @($lines -match 'NativeMenu page:' | ForEach-Object { ($_ -split 'NativeMenu page: ',2)[1] })
    nativeMenuPadRequested = $NativeMenuPad
    nativeMenuPadEvents = @($lines -match 'NativeMenu smoke pad:' | ForEach-Object { ($_ -split 'NativeMenu smoke pad: ',2)[1] })
    compatibilityTraceRequested = [bool]$CompatibilityTrace
    compatibilityEvents = @($lines -match 'Compatibility trace:' | ForEach-Object { ($_ -split 'Compatibility trace: ',2)[1] })
    frameTelemetryRequested = [bool]$FrameTelemetry; frameTelemetryPassed = $frameTelemetryPassed; frameSamples = $frameSamples
    inputTraceRequested = [bool]$InputTrace
    inputEvents = @($lines -match 'Input trace:' | ForEach-Object { ($_ -split 'Input trace: ',2)[1] })
    menuInputSent = $menuInputSent
    menuInputAbort = $menuInputAbort
    menuCaptures = @($menuCaptures.ToArray())
}
$json = $result | ConvertTo-Json -Depth 6
$json | Set-Content -LiteralPath (Join-Path $run 'result.json') -Encoding utf8
Write-Output $json
if (!$result.bootSmokePassed -or ($NativeMenuSelfTest -and !$result.nativeMenuSelfTestPassed) -or ($FrameTelemetry -and !$frameTelemetryPassed)) { exit 1 }
