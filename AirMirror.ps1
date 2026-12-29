# Starts the AirMirror receiver. Mode Nhanh = lowest delay, Muot = about 100 ms more delay but smoother.
param([ValidateSet('Nhanh','Muot')][string]$Mode = 'Nhanh')
$root = $PSScriptRoot
$exe  = Join-Path $root 'uxplay-src\build\uxplay.exe'
$ms   = if ($Mode -eq 'Muot') { 20 } else { -80 }
# only one receiver can run at a time: stop our own previous one
Get-Process uxplay -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe } | ForEach-Object {
    Stop-Process -Id $_.Id; $_.WaitForExit(5000) | Out-Null
}
$env:PATH = (Join-Path $root 'msys64\ucrt64\bin') + ';' + $env:PATH
$Host.UI.RawUI.WindowTitle = "AirMirror - $Mode"
Write-Host "AirMirror ($Mode). Close this window to stop."
& $exe -n AirMirror -nh -p 7100 -vs d3d12videosink -as wasapisink -fps 60 -lowlat $ms
