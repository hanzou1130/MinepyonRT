param(
    [switch]$Test,
    [switch]$WindowTest
)

$ErrorActionPreference = 'Stop'
$runtime = Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\NET Framework Setup\NDP\v4\Full'
if ($runtime.Release -lt 528040) {
    throw '.NET Framework 4.8 or later is required.'
}
$framework = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319'
if (-not (Test-Path -LiteralPath (Join-Path $framework 'csc.exe'))) {
    $framework = Join-Path $env:WINDIR 'Microsoft.NET\Framework\v4.0.30319'
}
$compiler = Join-Path $framework 'csc.exe'
if (-not (Test-Path -LiteralPath $compiler)) {
    throw '.NET Framework 4.8 or later is required. Install it before building.'
}

$output = Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) 'build\ProfilerMonitor'
New-Item -ItemType Directory -Path $output -Force | Out-Null
$sources = @(Get-ChildItem -LiteralPath $PSScriptRoot -Filter '*.cs' | ForEach-Object { $_.FullName })
$options = @('/nologo', '/langversion:5', '/warn:4', '/warnaserror+', '/optimize+', '/platform:anycpu')
foreach ($assembly in @('System.dll', 'System.Core.dll', 'System.Drawing.dll', 'System.Windows.Forms.dll')) {
    $options += '/reference:' + (Join-Path $framework $assembly)
}

$executable = Join-Path $output 'ProfilerMonitor.exe'
& $compiler @options '/target:winexe' ("/out:$executable") @sources
if ($LASTEXITCODE -ne 0) {
    throw 'Profiler Monitor compilation failed.'
}
Write-Output "Built: $executable"

if ($Test -or $WindowTest) {
    $testExecutable = Join-Path $output 'ProfilerMonitor.Tests.exe'
    $testSource = Join-Path $PSScriptRoot 'tests\ProfilerMonitorTests.cs'
    & $compiler @options '/target:exe' '/main:MinepyonRT.ProfilerMonitor.Tests.Program' ("/out:$testExecutable") @sources $testSource
    if ($LASTEXITCODE -ne 0) {
        throw 'Profiler Monitor test compilation failed.'
    }
    if ($WindowTest) {
        & $testExecutable '--window'
    } else {
        & $testExecutable
    }
    if ($LASTEXITCODE -ne 0) {
        throw 'Profiler Monitor tests failed.'
    }
}
