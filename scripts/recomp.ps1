[CmdletBinding()]
param(
    [ValidateSet('Check','Codegen','Build','Run','Launcher','Test','ListServer')][string]$Action = 'Check',
    [ValidateSet('Debug','Release','RelWithDebInfo')][string]$Configuration = 'Debug',
    [switch]$MenuTrace
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$sdk = Join-Path $root '.sdk/rexglue-0.15.0/win-amd64'
$rex = Join-Path $sdk 'bin/rexglue.exe'
$assets = Join-Path $root 'assets'
$xex = Join-Path $assets 'default.xex'
$manifest = Join-Path $root 'DriverSFRecomp_manifest.toml'
$logs = Join-Path $root 'logs'
$binary = Join-Path $root "out/build/win-amd64/$Configuration/DriverSFRecomp.exe"
$config = Join-Path $root 'config/game.toml'
if ($Action -eq 'Launcher') {
    & dotnet build (Join-Path $root 'launcher/DriverSFLauncher.csproj') -c Release --nologo
    if ($LASTEXITCODE -ne 0) { throw 'Launcher build failed.' }
    Start-Process -FilePath (Join-Path $root 'launcher/bin/Release/net10.0-windows/DriverSFLauncher.exe')
    exit 0
}
function Build-ListServer {
    $folder = Join-Path $root 'out/list-server'
    New-Item -ItemType Directory -Force $folder | Out-Null
    $program = Join-Path $folder 'list_server.exe'
    $sources = @('src/list_server.cpp', 'src/server_directory.cpp') | ForEach-Object { Join-Path $root $_ }
    & clang++ -std=c++23 -Wall -Wextra -O2 -static @sources -o $program -lws2_32 | Out-Host
    if ($LASTEXITCODE -ne 0) { throw 'List server build failed.' }
    return $program
}
if ($Action -eq 'ListServer') {
    $program = Build-ListServer
    Write-Host "List server: $program"
    & $program
    exit $LASTEXITCODE
}
if ($Action -eq 'Test') {
    $tests = Join-Path $root 'out/tests'
    New-Item -ItemType Directory -Force $tests | Out-Null
    $suites = [ordered]@{
        'pc_settings_test' = @('src/pc_settings.cpp')
        'lan_test'         = @('src/lan_protocol.cpp', 'src/lan_service.cpp', 'src/lan_address.cpp', 'src/lan_stats.cpp', 'src/server_list.cpp', 'src/server_directory.cpp')
    }
    foreach ($name in $suites.Keys) {
        $test = Join-Path $tests "$name.exe"
        $sources = @("tests/$name.cpp") + $suites[$name] | ForEach-Object { Join-Path $root $_ }
        & clang++ -std=c++23 -Wall -Wextra -O1 @sources -o $test -lws2_32 -liphlpapi
        if ($LASTEXITCODE -ne 0) { throw "Test build failed: $name" }
        $list = $null
        $arguments = @()
        if ($name -eq 'lan_test') {
            $program = Build-ListServer
            $list = Start-Process -FilePath $program -ArgumentList '30793' -PassThru -WindowStyle Hidden
            $arguments = @('127.0.0.1:30793')
        }
        try { & $test @arguments } finally { if ($list) { Stop-Process -Id $list.Id } }
        if ($LASTEXITCODE -ne 0) { throw "Tests failed: $name" }
    }
    exit 0
}
$missing = @()
if (Test-Path -LiteralPath $rex -PathType Leaf) {
    Write-Host 'ReXGlue SDK: present'
} else {
    $missing += 'ReXGlue SDK (run scripts/setup-sdk.ps1)'
}
if (Test-Path -LiteralPath $xex -PathType Leaf) {
    $stream = [System.IO.File]::OpenRead($xex)
    try {
        $magic = New-Object byte[] 4
        $count = $stream.Read($magic, 0, 4)
        if ($count -ne 4 -or [Text.Encoding]::ASCII.GetString($magic) -ne 'XEX2') {
            $missing += 'Valid XEX2 entrypoint (assets/default.xex)'
        } else {
            $hash = (Get-FileHash -LiteralPath $xex -Algorithm SHA256).Hash
            Write-Host "XEX SHA-256: $hash"
        }
    } finally { $stream.Dispose() }
} else { $missing += 'Original Xbox 360 game data (assets/default.xex)' }

$buildMissing = @()
foreach ($tool in @('cmake','ninja','clang','clang++')) {
    $command = Get-Command $tool -ErrorAction SilentlyContinue
    if ($command) { Write-Host "$tool : $($command.Source)" }
    else { $buildMissing += $tool }
}
if (Get-Command clang -ErrorAction SilentlyContinue) {
    $version = & clang --version | Select-Object -First 1
    Write-Host $version
    if ($version -notmatch 'clang version (\d+)' -or [int]$Matches[1] -lt 22) {
        $buildMissing += 'Clang 22 or newer'
    }
}
if (-not $env:WindowsSdkDir -or -not $env:VCToolsInstallDir) {
    $buildMissing += 'x64 Visual Studio Developer PowerShell (Windows SDK and C++ tools)'
}
if ($Action -eq 'Check') {
    if (!(Get-Command dotnet -ErrorAction SilentlyContinue)) {
        $buildMissing += '.NET 10 SDK for the launcher'
    } elseif (!(@(& dotnet --list-sdks) -match '^10\.')) {
        $buildMissing += '.NET 10 SDK for the launcher'
    } else { Write-Host '.NET 10 SDK: present' }
    foreach ($item in @($missing) + @($buildMissing)) { Write-Host "Missing: $item" }
    if ($missing.Count + $buildMissing.Count -gt 0) { exit 1 }
    Write-Host 'Preflight passed.'
    exit 0
}
if ($missing.Count) { throw ($missing -join '; ') }
if ($Action -eq 'Build' -and $buildMissing.Count) { throw ($buildMissing -join '; ') }
New-Item -ItemType Directory -Force $logs | Out-Null
Push-Location $root
try {
    switch ($Action) {
        'Codegen' {
            Remove-Item -LiteralPath (Join-Path $logs 'input-sha256.txt') -ErrorAction SilentlyContinue
            & $rex --log-file (Join-Path $logs 'codegen.log') codegen $manifest
            if ($LASTEXITCODE -ne 0) { throw "Codegen failed with exit code $LASTEXITCODE. See logs/codegen.log." }
            if ((Get-FileHash -LiteralPath $xex -Algorithm SHA256).Hash -ne $hash) { throw 'Input changed during code generation.' }
            Set-Content -LiteralPath (Join-Path $logs 'input-sha256.txt') -Value $hash -Encoding ascii
        }
        'Build' {
            $generatedStamp = Join-Path $logs 'input-sha256.txt'
            if (!(Test-Path -LiteralPath $generatedStamp -PathType Leaf) -or (Get-Content -LiteralPath $generatedStamp -Raw).Trim() -ne $hash) { throw 'Generated code fingerprint is missing or mismatched. Run Codegen for this dump before building.' }
            $stamp = Join-Path (Split-Path -Parent $binary) 'input-sha256.txt'
            Remove-Item -LiteralPath $stamp -ErrorAction SilentlyContinue
            & cmake --preset win-amd64 "-DCMAKE_PREFIX_PATH=$sdk" "-DDRIVERSF_MENU_TRACE=$(if ($MenuTrace) {'ON'} else {'OFF'})"
            if ($LASTEXITCODE -ne 0) { throw "CMake configure failed with exit code $LASTEXITCODE." }
            & cmake --build --preset "win-amd64-$($Configuration.ToLowerInvariant())"
            if ($LASTEXITCODE -ne 0) { throw "CMake build failed with exit code $LASTEXITCODE." }
            if (-not (Test-Path -LiteralPath $binary -PathType Leaf)) { throw "Expected executable missing: $binary" }
            if ((Get-FileHash -LiteralPath $xex -Algorithm SHA256).Hash -ne $hash) { throw 'Input changed during build.' }
            Set-Content -LiteralPath $stamp -Value $hash -Encoding ascii
        }
        'Run' {
            if (-not (Test-Path -LiteralPath $binary -PathType Leaf)) { throw 'Build the executable before running.' }
            $stamp = Join-Path (Split-Path -Parent $binary) 'input-sha256.txt'
            if (-not (Test-Path -LiteralPath $stamp) -or (Get-Content -LiteralPath $stamp -Raw).Trim() -ne $hash) { throw 'Build fingerprint missing or mismatched. Rebuild first.' }
            New-Item -ItemType Directory -Force (Split-Path -Parent $config) | Out-Null
            $userRoot = Join-Path $root 'profile'
            New-Item -ItemType Directory -Force $logs | Out-Null
            $logName = 'run-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + '.log'
            & $binary "--title.game_root=$assets" "--app.config_file=$config" "--app.user_root=$userRoot" "--app.log_root=$logs" "--log.file_name=$logName" "--ui.bind.settings="
            if ($LASTEXITCODE -ne 0) { throw "Game returned exit code $LASTEXITCODE." }
        }
    }
} finally { Pop-Location }


