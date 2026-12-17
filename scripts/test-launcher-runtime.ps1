[CmdletBinding()]
param([ValidateRange(10,120)][int]$Seconds=20,
      [ValidateSet('d3d12','vulkan')][string]$Backend='d3d12',
      [ValidateRange(-1,255)][int]$AdapterIndex=-1)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
if (Get-Process DriverSFRecomp,DriverSFLauncher -ErrorAction SilentlyContinue) {throw 'Close the running game and launcher before testing.'}
$stage=Join-Path $root ('out/validation/launcher-runtime-'+(Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
$release=Join-Path $root 'out/build/win-amd64/Release'
$launcher=Join-Path $root 'launcher/bin/Release/net10.0-windows'
$runtime=Join-Path $stage 'out/build/win-amd64/Release'
$assets=Join-Path $root 'assets'
$sourceHash=(Get-FileHash -LiteralPath (Join-Path $assets 'default.xex')).Hash
$runtimeHash=(Get-FileHash -LiteralPath (Join-Path $release 'DriverSFRecomp.exe')).Hash
New-Item -ItemType Directory -Path "$stage/config","$stage/launcher",$runtime,"$stage/profile" -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $root 'DriverSFRecomp_manifest.toml') -Destination $stage
Copy-Item "$launcher/*" "$stage/launcher" -Recurse
Copy-Item "$release/*.dll","$release/DriverSFRecomp.exe","$release/input-sha256.txt" $runtime
Get-ChildItem -LiteralPath (Join-Path $root 'profile') -Force | Copy-Item -Destination "$stage/profile" -Recurse -Force
$quotedAssets='"'+$assets.Replace('\','\\').Replace('"','\"')+'"'
[IO.File]::WriteAllText("$stage/config/launcher.toml",("[launcher]`nasset_root = $quotedAssets`n"))
$adapterTable=if ($Backend -eq 'd3d12') {'gpu.d3d12'} else {'gpu.vulkan'}
$adapterKey=if ($Backend -eq 'd3d12') {'adapter'} else {'device'}
[IO.File]::WriteAllText("$stage/config/game.toml",("[gpu]`ndriver = `"$Backend`"`nframe_limit = 60`nresolution_scale_x = 1`nresolution_scale_y = 1`n[ui]`nfullscreen = false`nwindow_width = 1280`nwindow_height = 720`n[$adapterTable]`n$adapterKey = $AdapterIndex`n"))
Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
$p=$null; $game=$null; $report=$null
$evidence=[ordered]@{stage=$stage;backend=$Backend;adapterIndex=$AdapterIndex;inputSha256=$sourceHash;runtimeSha256=$runtimeHash;report=$null;passed=$false;error=$null;sourceUnchanged=$false}
try {
    $p=Start-Process -FilePath "$stage/launcher/DriverSFLauncher.exe" -PassThru
    if (!$p.WaitForInputIdle(15000)) {throw 'Launcher did not become idle.'}
    Start-Sleep -Seconds 2
    $p.Refresh()
    $element=[System.Windows.Automation.AutomationElement]::FromHandle($p.MainWindowHandle)
    $condition=New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::NameProperty,'PLAY  >')
    $button=$element.FindFirst([System.Windows.Automation.TreeScope]::Descendants,$condition)
    if (!$button -or !$button.Current.IsEnabled) {throw 'Play control unavailable.'}
    $button.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    for ($i=0;$i -lt 30;$i++) {
        Start-Sleep -Seconds 1
        $report=Get-ChildItem "$stage/logs" -Filter '*.session.json' -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1
        if ($report) {
            $data=Get-Content -LiteralPath $report.FullName -Raw | ConvertFrom-Json
            if ($data.State -eq 'running') {$game=Get-Process -Id $data.Pid;break}
            if ($data.State -eq 'start-failed') {throw 'Launcher reported a start failure.'}
        }
    }
    if (!$game) {throw 'No launcher-started runtime was observed.'}
    if ($game.Path -ne (Join-Path $runtime 'DriverSFRecomp.exe')) {throw 'Session PID is not the isolated runtime.'}
    Start-Sleep -Seconds $Seconds
    $game.Refresh()
    if ($game.HasExited -or $game.MainWindowHandle -eq [IntPtr]::Zero) {throw 'Runtime exited early or did not create a window.'}
    if (!$game.CloseMainWindow() -or !$game.WaitForExit(30000)) {throw 'Runtime did not close normally.'}
    for ($i=0;$i -lt 10;$i++) {
        Start-Sleep -Seconds 1
        $data=Get-Content -LiteralPath $report.FullName -Raw | ConvertFrom-Json
        if ($data.State -ne 'running') {break}
    }
    $evidence.report=$report.FullName
    if ($data.State -ne 'exited' -or $data.ExitCode -ne 0 -or !$data.ProcessStarted -or $data.InputSha256 -ne $sourceHash -or $data.RuntimeSha256 -ne $runtimeHash -or !$data.Adapter -or $data.Settings.'gpu.driver' -ne $Backend -or $data.Settings.($adapterTable+'.'+$adapterKey) -ne [string]$AdapterIndex) {throw 'Launcher session report validation failed.'}
    $evidence.passed=$true
} catch {$evidence.error=$_.Exception.Message;throw}
finally {
    if ($game -and !$game.HasExited) {if ($game.Path -eq (Join-Path $runtime 'DriverSFRecomp.exe')) {$game.CloseMainWindow() | Out-Null;$game.WaitForExit(5000) | Out-Null}}
    if ($p -and !$p.HasExited) {$p.CloseMainWindow() | Out-Null;$p.WaitForExit(5000) | Out-Null}
    $evidence.sourceUnchanged=((Get-FileHash -LiteralPath (Join-Path $assets 'default.xex')).Hash -eq $sourceHash)
    $evidence | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $stage 'launcher-validation.json') -Encoding utf8
    Write-Host "Launcher evidence: $stage\launcher-validation.json"
}
