param([switch]$Test)

$ErrorActionPreference = 'Stop'
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere)) {
    throw 'Visual Studio or Build Tools with the C++ workload is required.'
}
$vcvars = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'VC\Auxiliary\Build\vcvars64.bat' | Select-Object -First 1
if (-not $vcvars) {
    throw 'Visual Studio C++ x64 build tools were not found.'
}

$cmakeCommand = Get-Command cmake.exe -ErrorAction SilentlyContinue
if ($cmakeCommand) {
    $cmake = $cmakeCommand.Source
} else {
    $cmake = Join-Path $env:USERPROFILE '.renesas\platform\cmake\4.4.2\cmake-4.4.2-windows-x86_64\bin\cmake.exe'
}
if (-not (Test-Path -LiteralPath $cmake)) {
    throw 'CMake 3.16 or later is required on PATH.'
}
$ninjaCommand = Get-Command ninja.exe -ErrorAction SilentlyContinue
if ($ninjaCommand) {
    $ninja = $ninjaCommand.Source
} else {
    $ninja = Join-Path $env:USERPROFILE '.renesas\platform\ninja-build\ninja.exe'
}
if (-not (Test-Path -LiteralPath $ninja)) {
    throw 'Ninja is required on PATH.'
}
$ctest = Join-Path (Split-Path $cmake -Parent) 'ctest.exe'
if ($Test -and -not (Test-Path -LiteralPath $ctest)) {
    throw 'ctest.exe was not found beside cmake.exe.'
}
$output = Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) 'build\ProfilerMonitorNative'
$command = 'call "{0}" >nul && "{1}" -S "{2}" -B "{3}" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_MAKE_PROGRAM={4}" && "{1}" --build "{3}"' -f $vcvars, $cmake, $PSScriptRoot, $output, $ninja
if ($Test) {
    $command += ' && "{0}" --test-dir "{1}" --output-on-failure' -f $ctest, $output
}
& $env:ComSpec /d /s /c $command
if ($LASTEXITCODE -ne 0) {
    throw 'Profiler Monitor build or tests failed.'
}
Write-Output "Built: $(Join-Path $output 'ProfilerMonitor.exe')"
