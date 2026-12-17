$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$base = Join-Path $root '.sdk'
$archive = Join-Path $base 'rexglue-sdk-0.15.0-win-amd64.zip'
$install = Join-Path $base 'rexglue-0.15.0'
$exe = Join-Path $install 'win-amd64/bin/rexglue.exe'
$expected = '4e0677a3057a93f0f83dfd71ca0a084daa671329bef5b97e3e9d013215d277c0'
New-Item -ItemType Directory -Force $base | Out-Null
if (-not (Test-Path -LiteralPath $archive)) {
    $temp = "$archive.partial"
    & curl.exe --fail --location --retry 2 --output $temp 'https://github.com/rexglue/rexglue-sdk/releases/download/v0.15.0/rexglue-sdk-0.15.0-win-amd64.zip'
    if ($LASTEXITCODE -ne 0) { throw 'SDK download failed.' }
    if ((Get-FileHash -LiteralPath $temp -Algorithm SHA256).Hash -ne $expected) { throw 'Downloaded SDK hash mismatch.' }
    Move-Item -LiteralPath $temp -Destination $archive
}
if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ne $expected) { throw 'SDK archive hash mismatch.' }
if (-not (Test-Path -LiteralPath $exe)) {
    Expand-Archive -LiteralPath $archive -DestinationPath $install -Force
}
& $exe --version
if ($LASTEXITCODE -ne 0) { throw 'SDK executable failed.' }

