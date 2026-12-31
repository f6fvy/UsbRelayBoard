# Builds UsbRelayBoard in 32 and 64 bits, runs the self-test and makes the release zip in dist.
# The PDB files are kept in dist\symbols (not distributed, used to analyse a crash).

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$msbuild = & $vswhere -latest -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if (-not $msbuild) { throw 'MSBuild not found' }

if ((Get-Content "$root\UsbRelayBoard.rc" -Raw) -notmatch '"FileVersion", "([^"]+)"') { throw 'Version not found' }
$name = "UsbRelayBoard-$($Matches[1])"

$dist = Join-Path $root 'dist'
$stage = Join-Path $dist $name
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Force "$stage\examples" | Out-Null

$symbols = Join-Path $dist "symbols\$name"

foreach ($platform in 'x86', 'x64') {
    & $msbuild "$root\UsbRelayBoard.sln" -t:Rebuild -m -p:Configuration=Release -p:Platform=$platform -v:minimal -nologo
    if ($LASTEXITCODE -ne 0) { throw "Build failed ($platform)" }

    $out = "$root\Release\$platform"
    & "$out\SelfTest.exe" | Select-String '^FAIL|failures' | ForEach-Object { Write-Host $_ }
    if ($LASTEXITCODE -ne 0) { throw "Self-test failed ($platform)" }

    New-Item -ItemType Directory "$stage\$platform" | Out-Null
    Copy-Item "$out\UsbRelayBoard.dll", "$out\UsbRelayBoard.lib", "$out\UsbRelayTest.exe" "$stage\$platform"
    New-Item -ItemType Directory -Force "$symbols\$platform" | Out-Null
    Copy-Item "$out\UsbRelayBoard.pdb", "$out\UsbRelayTest.pdb" "$symbols\$platform"
}

Copy-Item "$root\UsbRelayBoard.h", "$root\README.md", "$root\DESIGN.md", "$root\LICENSE.txt", "$root\release_UsbRelayBoard.txt" $stage
Copy-Item "$root\examples\relay.py", "$root\examples\Relay.cs", "$root\UsbRelayTest\UsbRelayTest.c" "$stage\examples"

# Not Compress-Archive: it writes '\' as path separator instead of '/'
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
if (Test-Path "$dist\$name.zip") { Remove-Item "$dist\$name.zip" }
$zip = [System.IO.Compression.ZipFile]::Open("$dist\$name.zip", 'Create')
try {
    foreach ($file in Get-ChildItem -Recurse -File $stage | Sort-Object FullName) {
        $entry = $file.FullName.Substring($dist.Length + 1).Replace('\', '/')
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $file.FullName, $entry) | Out-Null
    }
}
finally { $zip.Dispose() }

Remove-Item $stage -Recurse -Force
Write-Host "$dist\$name.zip"
