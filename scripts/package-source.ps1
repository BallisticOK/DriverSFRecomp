[CmdletBinding()]
param()
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$files=@('.gitignore','CMakeLists.txt','CMakePresets.json','DriverSFRecomp_manifest.toml','README.md','ROADMAP.md','TODO.md','prompt.md','CLAUDE.md','AGENTS.md')
foreach($folder in @('src','launcher','scripts','docs','tests')) {
    $allowed=@('.cpp','.h','.cs','.csproj','.ps1','.cmd','.py','.md')
    $files+=@(Get-ChildItem -LiteralPath (Join-Path $root $folder) -File | Where-Object {$allowed -contains $_.Extension} | ForEach-Object {"$folder/$($_.Name)"})
}
$files=@($files | Sort-Object -Unique)
$destination=Join-Path $root 'out/packages'
New-Item -ItemType Directory -Path $destination -Force | Out-Null
$archive=Join-Path $destination ('DriverSFRecomp-source-'+(Get-Date -Format 'yyyyMMdd-HHmmss-fff')+'.zip')
$temp=$archive+'.partial'
try {
    $zip=[IO.Compression.ZipFile]::Open($temp,[IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach($name in $files) {
            $path=Join-Path $root $name
            if((Get-Item -LiteralPath $path).Attributes -band [IO.FileAttributes]::ReparsePoint){throw "Refusing linked source: $name"}
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,$path,$name,[IO.Compression.CompressionLevel]::Optimal)
        }
    } finally {$zip.Dispose()}
    $zip=[IO.Compression.ZipFile]::OpenRead($temp)
    try {
        $actual=@($zip.Entries | ForEach-Object {$_.FullName} | Sort-Object)
        if(Compare-Object $files $actual){throw 'Unexpected archive contents.'}
        foreach($entry in $zip.Entries) {
            $stream=$entry.Open()
            try {
                $sha=[Security.Cryptography.SHA256]::Create()
                try {$hash=[BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','')} finally {$sha.Dispose()}
                if($hash -ne (Get-FileHash -LiteralPath (Join-Path $root $entry.FullName)).Hash){throw "Archive hash mismatch: $($entry.FullName)"}
            } finally {$stream.Dispose()}
        }
    } finally {$zip.Dispose()}
    Move-Item -LiteralPath $temp -Destination $archive
    Write-Output "Verified source-only package: $archive ($($files.Count) files)"
} finally {if(Test-Path -LiteralPath $temp){Remove-Item -LiteralPath $temp}}
