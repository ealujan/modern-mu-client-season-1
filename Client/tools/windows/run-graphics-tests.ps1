<#
.SYNOPSIS
Runs the packaged tests that need a graphics card (OpenGL and SDL GPU: CTest's labels gl and gpu) on this PC.

.DESCRIPTION
build.ps1 -GraphicsTests packages these tests with this script, and the Windows build workflow leaves that zip as an
artifact. Every test must open its device: one that cannot open OpenGL or an SDL GPU device fails instead of skipping
(MU_CLIENT_REQUIRE_GL=1 and MU_CLIENT_REQUIRE_GPU=1). Each program's output goes to results\<program>.txt, the summary
to results\summary.txt and, when a parity test's pictures differ, both pictures to results\parity\.

SDL GPU opens its device with validation. On Direct3D 12, SDL's first choice on Windows, that needs Windows' optional
feature Graphics Tools: without it SDL warns "Validation layers not found" and the GPU tests fail on that warning.

.PARAMETER Data
The client's Data folder: Client\assets\Data of a clone, or the one beside main.exe. By default, Data beside this
script.

.PARAMETER AllowSkips
Lets a test that cannot open its device skip instead of failing, for a PC without a graphics card such as CI's runners.

.PARAMETER TimeoutSeconds
How long one program may run before it is stopped and counted as failed.

.EXAMPLE
.\run-graphics-tests.cmd -Data C:\MuRet\Data
#>
[CmdletBinding()]
param(
    [string]$Data = (Join-Path $PSScriptRoot 'Data'),
    [switch]$AllowSkips,
    [int]$TimeoutSeconds = 900
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 3.0

if (-not (Test-Path -PathType Container $Data)) {
    throw "There is no Data folder in ${Data}: pass -Data with the client's Data (Client\assets\Data of a clone, or the one beside main.exe)"
}
$Data = (Resolve-Path $Data).Path
$Results = Join-Path $PSScriptRoot 'results'
if (Test-Path $Results) {
    Remove-Item -Recurse -Force $Results
}
New-Item -ItemType Directory -Force $Results | Out-Null

# The tests read the repo's folders from the package's repo\, since this PC may not have the repo. Its Data is a
# junction to the client's while the tests run, deleted at the end: deleting the package with it inside could follow
# it into the client's Data.
$env:MU_CLIENT_GOLDEN_DIR = $Data
$env:MU_CLIENT_REPO_DIR = Join-Path $PSScriptRoot 'repo'
$DataLink = Join-Path $env:MU_CLIENT_REPO_DIR 'Client\assets\Data'
function Remove-DataLink {
    if (Test-Path $DataLink) {
        # Without the recursive flag it deletes the junction alone, and refuses a real folder with files.
        [System.IO.Directory]::Delete($DataLink)
    }
}
$env:MU_PARITY_OUTPUT = Join-Path $Results 'parity'
$font = Join-Path $env:WINDIR 'Fonts\arial.ttf'
if (-not $env:MU_CLIENT_FONT_FILE -and (Test-Path $font)) {
    $env:MU_CLIENT_FONT_FILE = $font
}
if ($AllowSkips) {
    Remove-Item -ErrorAction SilentlyContinue Env:MU_CLIENT_REQUIRE_GL, Env:MU_CLIENT_REQUIRE_GPU
} else {
    $env:MU_CLIENT_REQUIRE_GL = '1'
    $env:MU_CLIENT_REQUIRE_GPU = '1'
}

$Summary = New-Object System.Collections.Generic.List[string]
function Write-Summary([string]$Text) {
    Write-Host $Text
    $Summary.Add($Text)
}

Write-Summary "Package: $(Split-Path -Leaf $PSScriptRoot)"
Write-Summary "Windows: $([Environment]::OSVersion.VersionString)"
foreach ($card in @(Get-CimInstance Win32_VideoController)) {
    Write-Summary "Graphics card: $($card.Name), driver $($card.DriverVersion)"
}
if (-not (Test-Path (Join-Path $env:WINDIR 'System32\d3d12SDKLayers.dll'))) {
    Write-Summary ('Warning: Graphics Tools is not installed, so the SDL GPU tests fail on Direct3D 12 with "Validation ' +
        'layers not found". Add it in Settings > System > Optional features, or as administrator with: ' +
        'Add-WindowsCapability -Online -Name Tools.Graphics.DirectX~~~~0.0.1.0')
}
Write-Summary "Data: $Data"
Write-Summary ''

# GoogleTest's own lines: "[  PASSED  ] 9 tests.", "[  SKIPPED ] 2 tests, listed below:" and one
# "[  FAILED  ] Suite.Test" per failure (twice: when it ends and in the list at the end).
function Get-Count([string]$Log, [string]$Status) {
    $line = Select-String -Path $Log -Pattern "^\[  $Status *\] (\d+) tests?" | Select-Object -Last 1
    if ($line) {
        return [int]$line.Matches[0].Groups[1].Value
    }
    return 0
}

$failed = @()
$programs = @(Get-ChildItem $PSScriptRoot -Filter 'test_*.exe' | Sort-Object Name)
if ($programs.Count -eq 0) {
    throw "There is no test_*.exe beside the script in ${PSScriptRoot}: run it from the unzipped package"
}
Remove-DataLink
New-Item -ItemType Junction -Path $DataLink -Target $Data | Out-Null
try {
    foreach ($program in $programs) {
        $log = Join-Path $Results "$($program.BaseName).txt"
        $errors = Join-Path $Results "$($program.BaseName).stderr.txt"
        $process = Start-Process -FilePath $program.FullName -WorkingDirectory $PSScriptRoot -NoNewWindow -PassThru `
            -RedirectStandardOutput $log -RedirectStandardError $errors
        # Windows PowerShell only fills ExitCode if the handle was read while the process ran.
        $null = $process.Handle
        if (-not $process.WaitForExit($TimeoutSeconds * 1000)) {
            $process.Kill()
            $process.WaitForExit()
            $failed += $program.BaseName
            Write-Summary "$($program.BaseName): stopped after $TimeoutSeconds s"
            continue
        }
        $process.WaitForExit()
        if ((Get-Item $errors).Length -eq 0) {
            Remove-Item $errors
        }
        $text = "$($program.BaseName): $(Get-Count $log 'PASSED') passed"
        $skipped = Get-Count $log 'SKIPPED'
        if ($skipped -gt 0) {
            $text += ", $skipped skipped"
        }
        if ($process.ExitCode -ne 0) {
            $failed += $program.BaseName
            $names = @(Select-String -Path $log -Pattern '^\[  FAILED  \] ([^ ,]+\.[^ ,]+)' |
                ForEach-Object { $_.Matches[0].Groups[1].Value } | Select-Object -Unique)
            if ($names.Count -gt 0) {
                $text += ", FAILED: $($names -join ', ')"
            } else {
                $text += ", ended with exit code $($process.ExitCode)"
            }
        }
        Write-Summary $text
    }
} finally {
    Remove-DataLink
}

Write-Summary ''
if ($failed.Count -gt 0) {
    Write-Summary "$($failed.Count) of $($programs.Count) programs failed. Their output is in $Results"
} else {
    Write-Summary "All $($programs.Count) programs passed."
}
if ((Test-Path $env:MU_PARITY_OUTPUT) -and @(Get-ChildItem -Recurse -File $env:MU_PARITY_OUTPUT).Count -gt 0) {
    Write-Summary "The pictures that differ are in $env:MU_PARITY_OUTPUT"
}
[System.IO.File]::WriteAllLines((Join-Path $Results 'summary.txt'), [string[]]$Summary,
    (New-Object System.Text.UTF8Encoding $false))
if ($failed.Count -gt 0) {
    exit 1
}
