# Makes packaging\out\AirMirror-Setup-<version>.exe. The core must already be built (see ms.sh).
param([switch]$StageOnly)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot; $stage = "$PSScriptRoot\stage"
$version = ([xml](Get-Content "$root\app\AirMirror\AirMirror.csproj")).Project.PropertyGroup.Version
$env:DOTNET_CLI_TELEMETRY_OPTOUT = '1'
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
& 'C:\Program Files\dotnet\dotnet.exe' publish "$root\app\AirMirror" -c Release -r win-x64 --self-contained -o $stage --nologo -v q
if ($LASTEXITCODE) { throw 'publish failed' }
& "$root\msys64\ucrt64\bin\python.exe" -I "$PSScriptRoot\collect-core.py" "$stage\core"
if ($LASTEXITCODE) { throw 'collect failed' }
Copy-Item "$root\uxplay-src\LICENSE" "$stage\LICENSE.txt"
Copy-Item "$PSScriptRoot\GIAY-PHEP.txt" $stage
Push-Location "$root\uxplay-src"
git add -N lib renderers uxplay.cpp   # so that new files appear in the diff; commits nothing
$commit = '026f9ba0a59d41002958e32f594c50d4be12c687'   # the original UxPlay that our changes start from; update after merging a newer one
cmd /c "(echo UxPlay commit $commit& git diff $commit -- lib renderers uxplay.cpp) > `"$stage\uxplay-airmirror.patch`""
Pop-Location
if ($StageOnly) { return }
& "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe" /Qp "/DVersion=$version" "$PSScriptRoot\setup.iss"
if ($LASTEXITCODE) { throw 'setup failed' }
Get-ChildItem "$PSScriptRoot\out" | ForEach-Object { "$($_.Name) $([math]::Round($_.Length / 1MB)) MB" }
