[CmdletBinding()]
param([string]$Archive, [switch]$CodegenOnly)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
if (!$Archive) {
    & (Join-Path $PSScriptRoot 'package-source.ps1') | Write-Host
    $Archive=(Get-ChildItem (Join-Path $root 'out/packages/DriverSFRecomp-source-*.zip') -File | Sort-Object LastWriteTime -Descending | Select-Object -First 1).FullName
}
$Archive=(Resolve-Path -LiteralPath $Archive).Path
$stage=Join-Path $root ('out/validation/source-'+(Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
New-Item -ItemType Directory -Path $stage | Out-Null
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip=[IO.Compression.ZipFile]::OpenRead($Archive)
try {
    foreach($entry in $zip.Entries) {
        if ($entry.FullName -notmatch '^(?:(?:src|launcher|scripts|docs|tests)/[^/]+\.(?:cpp|h|cs|csproj|ps1|cmd|py|md)|\.gitignore|CMakeLists\.txt|CMakePresets\.json|DriverSFRecomp_manifest\.toml|README\.md|ROADMAP\.md|TODO\.md|prompt\.md|CLAUDE\.md|AGENTS\.md)$' -or $entry.FullName -match '\.\.|\\|:') {throw "Unexpected source archive entry: $($entry.FullName)"}
    }
} finally {$zip.Dispose()}
Expand-Archive -LiteralPath $Archive -DestinationPath $stage
New-Item -ItemType Directory -Path (Join-Path $stage 'assets'),(Join-Path $stage '.sdk') | Out-Null
$source=Join-Path $root 'assets/default.xex'
$inputHash=(Get-FileHash -LiteralPath $source).Hash
Copy-Item -LiteralPath $source -Destination (Join-Path $stage 'assets/default.xex')
if ((Get-FileHash -LiteralPath (Join-Path $stage 'assets/default.xex')).Hash -ne $inputHash) {throw 'Copied input mismatch.'}
$sdkArchive=Join-Path $root '.sdk/rexglue-sdk-0.15.0-win-amd64.zip'
if (Test-Path -LiteralPath $sdkArchive) {Copy-Item -LiteralPath $sdkArchive -Destination (Join-Path $stage '.sdk')}
$report=[ordered]@{stage=$stage; archive=$Archive; archiveSha256=(Get-FileHash -LiteralPath $Archive).Hash; inputSha256=$inputHash; sdk=$false; preflight=$false; codegen=$false; nativeBuild=$false; launcherBuild=$false; launcherSelfTest=$false; codegenOnly=[bool]$CodegenOnly; sourceInputUnchanged=$false; error=$null}
try {
    & (Join-Path $stage 'scripts/setup-sdk.ps1')
    $report.sdk=$true
    & (Join-Path $stage 'scripts/native.cmd') Check Release
    if ($LASTEXITCODE -ne 0) {throw 'Staged preflight failed.'}
    $report.preflight=$true
    & (Join-Path $stage 'scripts/native.cmd') Codegen Release
    if ($LASTEXITCODE -ne 0) {throw 'Staged code generation failed.'}
    $report.codegen=$true
    if (!$CodegenOnly) {
        & (Join-Path $stage 'scripts/native.cmd') Build Release
        if ($LASTEXITCODE -ne 0) {throw 'Staged native build failed.'}
        & (Join-Path $stage 'scripts/native.cmd') Test
        if ($LASTEXITCODE -ne 0) {throw 'Staged model tests failed.'}
        $stamp=Join-Path $stage 'out/build/win-amd64/Release/input-sha256.txt'
        if ((Get-Content -LiteralPath $stamp -Raw).Trim() -ne $inputHash) {throw 'Staged binary fingerprint mismatch.'}
        $report.nativeBuild=$true
        & dotnet build (Join-Path $stage 'launcher/DriverSFLauncher.csproj') -c Release --nologo
        if ($LASTEXITCODE -ne 0) {throw 'Staged launcher build failed.'}
        $report.launcherBuild=$true
        $launcher=Join-Path $stage 'launcher/bin/Release/net10.0-windows/DriverSFLauncher.exe'
        $p=Start-Process -FilePath $launcher -ArgumentList '--self-test' -WorkingDirectory $stage -PassThru -Wait
        if ($p.ExitCode -ne 0) {throw "Staged launcher self-test returned $($p.ExitCode)."}
        $report.launcherSelfTest=$true
    }
} catch {$report.error=$_.Exception.Message; throw} finally {
    $report.sourceInputUnchanged=((Get-FileHash -LiteralPath $source).Hash -eq $inputHash)
    $report | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $stage 'validation.json') -Encoding utf8
    Write-Host "Validation evidence: $stage\validation.json"
}
