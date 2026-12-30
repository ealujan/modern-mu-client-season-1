<#
.SYNOPSIS
Builds the MuRet client on Windows with MSVC, Ninja and vcpkg, and can package it as a zip.

.DESCRIPTION
Finds Visual Studio 2022 or newer with the C++ x64 tools and enters its developer shell, keeps a vcpkg clone at the
builtin-baseline of vcpkg.json (as CI does), then configures and builds with the windows-x64-ninja-* presets.
Running it again builds only what changed.

.PARAMETER Config
Release (the default) or Debug.

.PARAMETER Tests
Builds every target and runs the tests with CTest. Without it, only main.exe is built.

.PARAMETER Package
Copies main.exe, its DLLs, crashpad_handler.exe, a muret-client.ini and the Data folder to build\package\<name>\ and zips it.
Builds with debug information (MU_PACKAGE_SYMBOLS) and the commit (MU_BUILD_COMMIT), and leaves the binaries with their
PDBs in build\package\symbols\ and the crash reports' version in build\package\symbols-version.txt: the PDBs stay out of
the zip, and CI uploads them to BugSplat under that version. The interface's skins go inside main.exe (MU_SKIN_FOLDER
off), with no skin tools.

.PARAMETER NoData
With -Package, leaves Client\assets\Data out: main.exe then looks for a Data folder beside it.

.PARAMETER NoObfuscation
Builds main.exe without the packet obfuscation layer the lab server expects (MU_XOR_REMAP=OFF), for a server that speaks
like the original main.exe. With -Package, the package's name says so. Without it, the layer is built.

.PARAMETER GraphicsTests
Builds the tests that need a graphics card (CTest's labels gl and gpu, the graphics_tests target) and packages them,
with their DLLs, the folders of the repo they read and run-graphics-tests.ps1, in build\package\<name>.zip, to run on a
PC with a real card. Release only: Debug's Visual C++ runtime is not redistributable. The zip has no Data.

.PARAMETER Clean
Deletes the preset's build folder first.

.PARAMETER Jobs
How many files to compile at once. By default Ninja's choice; lower it if cl runs out of memory (C1060).

.PARAMETER Define
CMake cache variables for the configure step, for example MURET_PROFILER=ON.

.PARAMETER VcpkgRoot
A vcpkg clone to use as it is. By default the script keeps its own clone in %LOCALAPPDATA%\MuRet\vcpkg.

.EXAMPLE
Client\tools\windows\build.cmd

.EXAMPLE
Client\tools\windows\build.cmd -Package

.EXAMPLE
Client\tools\windows\build.cmd -NoObfuscation

.EXAMPLE
Client\tools\windows\build.cmd -Config Debug -Tests

.EXAMPLE
Client\tools\windows\build.cmd -GraphicsTests
#>
[CmdletBinding()]
param(
    [ValidateSet('Release', 'Debug')]
    [string]$Config = 'Release',
    [switch]$Tests,
    [switch]$Package,
    [switch]$NoData,
    [switch]$NoObfuscation,
    [switch]$GraphicsTests,
    [switch]$Clean,
    [int]$Jobs = 0,
    [string[]]$Define = @(),
    [string]$VcpkgRoot = ''
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 3.0

$Repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..\..')).Path
$Preset = if ($Config -eq 'Debug') { 'windows-x64-ninja-debug' } else { 'windows-x64-ninja-release' }
$BuildDir = Join-Path $Repo "build\$Preset"
$BinDir = Join-Path $BuildDir 'bin'
$RepoData = Join-Path $Repo 'Client\assets\Data'
$FontFile = Join-Path $env:WINDIR 'Fonts\arial.ttf'

function Write-Step([string]$Text) {
    Write-Host "== $Text" -ForegroundColor Cyan
}

# Windows PowerShell turns a native command's stderr into errors when $ErrorActionPreference is Stop.
function Invoke-Native([string]$Command, [string[]]$Arguments) {
    Write-Host "> $Command $($Arguments -join ' ')" -ForegroundColor DarkGray
    $previous = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        & $Command @Arguments | Out-Host
    } finally {
        $ErrorActionPreference = $previous
    }
    if ($LASTEXITCODE -ne 0) {
        throw "$Command failed with exit code $LASTEXITCODE"
    }
}

function Test-Native([string]$Command, [string[]]$Arguments) {
    $previous = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        & $Command @Arguments 2>&1 | Out-Null
    } finally {
        $ErrorActionPreference = $previous
    }
    return $LASTEXITCODE -eq 0
}

function Enter-MsvcShell {
    if ((Get-Command cl.exe -ErrorAction SilentlyContinue) -and $env:VSCMD_ARG_TGT_ARCH -eq 'x64') {
        return
    }
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path $vswhere)) {
        throw 'Visual Studio 2022 or newer is not installed (there is no vswhere.exe)'
    }
    $vs = & $vswhere -latest -products * -version '[17.0,)' `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) {
        throw 'No Visual Studio 2022 or newer has the MSVC x64 tools: add "Desktop development with C++" in the Visual Studio Installer'
    }
    Write-Step "Visual Studio developer shell ($vs)"
    Import-Module (Join-Path $vs 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll')
    Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
}

function Assert-Tools {
    if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
        throw 'git is not on the PATH: install Git for Windows'
    }
    foreach ($tool in 'cmake', 'ninja') {
        if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) {
            throw "$tool is not on the PATH: add ""C++ CMake tools for Windows"" in the Visual Studio Installer"
        }
    }
}

# The baseline pins the port versions, and the clone's checkout the scripts that build them: CI checks out the
# baseline too, so both build the same thing.
function Initialize-Vcpkg {
    $baseline = (Get-Content -Raw (Join-Path $Repo 'vcpkg.json') | ConvertFrom-Json).'builtin-baseline'
    if ($VcpkgRoot) {
        $root = (Resolve-Path $VcpkgRoot).Path
        if (-not (Test-Path (Join-Path $root 'scripts\buildsystems\vcpkg.cmake'))) {
            throw "$root is not a vcpkg clone"
        }
        if (-not (Test-Native git @('-C', $root, 'cat-file', '-e', "$baseline^{commit}"))) {
            throw "The vcpkg clone in $root lacks the baseline $baseline of vcpkg.json: update it with git -C ""$root"" pull"
        }
    } else {
        $root = Join-Path $env:LOCALAPPDATA 'MuRet\vcpkg'
        if (-not (Test-Path (Join-Path $root '.git'))) {
            Write-Step "vcpkg clone in $root"
            New-Item -ItemType Directory -Force (Split-Path $root) | Out-Null
            Invoke-Native git @('clone', 'https://github.com/microsoft/vcpkg', $root)
        }
        $head = (& git -C $root rev-parse HEAD).Trim()
        if ($head -ne $baseline) {
            Write-Step "vcpkg at the baseline $baseline"
            if (-not (Test-Native git @('-C', $root, 'cat-file', '-e', "$baseline^{commit}"))) {
                Invoke-Native git @('-C', $root, 'fetch', 'origin')
            }
            Invoke-Native git @('-C', $root, '-c', 'advice.detachedHead=false', 'checkout', '--quiet', $baseline)
            Remove-Item -Force -ErrorAction SilentlyContinue (Join-Path $root 'vcpkg.exe')
        }
    }
    if (-not (Test-Path (Join-Path $root 'vcpkg.exe'))) {
        Write-Step 'vcpkg bootstrap'
        Invoke-Native (Join-Path $root 'bootstrap-vcpkg.bat') @('-disableMetrics')
    }
    return $root
}

function Write-ClientIni([string]$Path, [string]$DataPath) {
    $lines = @(
        '; The Text.bmd of this Data names no font face, so the font goes here.',
        '[Data]',
        "Path = ""$DataPath""",
        '',
        '[Video]',
        "FontFile = ""$FontFile""",
        '',
        '; [Server]',
        '; Host = 127.0.0.1',
        '; Port = 44405',
        '; Version = 10209',
        '; Serial = MULORDSVERSAO102'
    )
    [System.IO.File]::WriteAllLines($Path, [string[]]$lines, (New-Object System.Text.UTF8Encoding $false))
}

function Get-PackageName([string]$Prefix = 'muret-client') {
    $cmakeLists = Get-Content -Raw (Join-Path $Repo 'CMakeLists.txt')
    $version = [regex]::Match($cmakeLists, 'project\(MuRet\s+VERSION\s+([0-9.]+)').Groups[1].Value
    $name = "$Prefix-$version"
    $clean = Test-Native git @('-C', $Repo, 'diff', '--quiet', 'HEAD')
    $tagged = Test-Native git @('-C', $Repo, 'describe', '--exact-match', '--tags', '--match', "v$version", 'HEAD')
    if (-not ($clean -and $tagged)) {
        $name += '-' + (& git -C $Repo rev-parse --short=8 HEAD).Trim()
        if (-not $clean) {
            $name += '-dirty'
        }
    }
    $name += '-windows-x64'
    if ($Config -eq 'Debug') {
        $name += '-debug'
    }
    if ($Prefix -eq 'muret-client') {
        if ($NoObfuscation) {
            $name += '-no-obfuscation'
        }
        if ($NoData) {
            $name += '-no-data'
        }
    }
    return $name
}

function Get-DllImports([string]$File) {
    $lines = & dumpbin /nologo /dependents $File
    if ($LASTEXITCODE -ne 0) {
        throw "dumpbin failed on $File"
    }
    foreach ($line in $lines) {
        if ($line -match '^\s+(\S+\.dll)\s*$') {
            $Matches[1]
        }
    }
}

function Find-VcRuntime {
    if (-not $env:VCToolsRedistDir) {
        return $null
    }
    $crt = Get-ChildItem -Directory -ErrorAction SilentlyContinue (Join-Path $env:VCToolsRedistDir 'x64') |
        Where-Object { $_.Name -match '^Microsoft\.VC\d+\.CRT$' } | Select-Object -First 1
    if ($crt) {
        return $crt.FullName
    }
    return $null
}

# The executables and every DLL they import, transitively, from bin\ and, in Release, the Visual C++ runtime, so the
# zip runs on a PC without it (Debug's is not redistributable). Windows' own DLLs are in neither folder and stay out.
function Copy-WithImports([string]$Dir, [string[]]$Executables) {
    $folders = @($BinDir)
    if ($Config -eq 'Release') {
        $crt = Find-VcRuntime
        if ($crt) {
            $folders += $crt
        } else {
            Write-Warning 'The Visual C++ runtime DLLs were not found: the package needs the VC++ redistributable installed'
        }
    }
    $sources = @{}
    foreach ($folder in $folders) {
        foreach ($dll in Get-ChildItem $folder -Filter *.dll) {
            $key = $dll.Name.ToLowerInvariant()
            if (-not $sources.ContainsKey($key)) {
                $sources[$key] = $dll.FullName
            }
        }
    }
    foreach ($executable in $Executables) {
        Copy-Item $executable $Dir
    }
    $copied = @{}
    $queue = @($Executables)
    while ($queue.Count -gt 0) {
        $next = @()
        foreach ($file in $queue) {
            foreach ($name in @(Get-DllImports $file)) {
                $key = $name.ToLowerInvariant()
                if ($sources.ContainsKey($key) -and -not $copied.ContainsKey($key)) {
                    $copied[$key] = $true
                    Copy-Item $sources[$key] $Dir
                    $next += $sources[$key]
                }
            }
        }
        $queue = $next
    }
}

# The version the crash reports carry: CrashpadReporter.cpp's MU_VERSION, "+" and the first 12 characters of
# MU_BUILD_COMMIT. BugSplat matches a crash to its symbols by it, so the workflow reads it from symbols-version.txt
# instead of building it again. MU_VERSION is CMake's PROJECT_VERSION, which the build folder's CMakeCache.txt keeps
# as CMAKE_PROJECT_VERSION once the configure has run.
function Get-CrashVersion {
    $cache = Join-Path $BuildDir 'CMakeCache.txt'
    $line = Select-String -Path $cache -Pattern '^CMAKE_PROJECT_VERSION:[A-Z]+=(.+)$' | Select-Object -First 1
    if (-not $line) {
        throw "There is no CMAKE_PROJECT_VERSION in ${cache}: the configure did not run"
    }
    $commit = (& git -C $Repo rev-parse HEAD).Trim()
    return "$($line.Matches[0].Groups[1].Value.Trim())+$($commit.Substring(0, 12))"
}

# The folders with the PDBs of the DLLs: the build's own bin\ and the vcpkg ones of the triplet (vcpkg_installed
# keeps the Debug build's in debug\bin).
function Get-PdbFolders {
    $folders = @($BinDir)
    $cache = Join-Path $BuildDir 'CMakeCache.txt'
    $line = Select-String -Path $cache -Pattern '^VCPKG_TARGET_TRIPLET:[A-Z]+=(.+)$' | Select-Object -First 1
    if (-not $line) {
        throw "There is no VCPKG_TARGET_TRIPLET in ${cache}: the configure did not run"
    }
    $installed = Join-Path $BuildDir ('vcpkg_installed\' + $line.Matches[0].Groups[1].Value.Trim())
    $folders += Join-Path $installed $(if ($Config -eq 'Debug') { 'debug\bin' } else { 'bin' })
    return $folders
}

# main.exe, the DLLs of the package and, when the build left them, their PDBs: --dumpSyms reads each binary beside
# its PDB. A DLL without PDB is named, so a missing one shows in the log.
function Copy-Symbols([string]$Dir, [string]$SymbolsDir) {
    New-Item -ItemType Directory -Force $SymbolsDir | Out-Null
    $pdbFolders = Get-PdbFolders
    foreach ($file in Get-ChildItem $Dir -File | Where-Object { $_.Extension -in '.exe', '.dll' }) {
        $pdbName = [System.IO.Path]::ChangeExtension($file.Name, '.pdb')
        $pdb = $pdbFolders | ForEach-Object { Join-Path $_ $pdbName } | Where-Object { Test-Path $_ } |
            Select-Object -First 1
        if ($pdb) {
            Copy-Item $file.FullName $SymbolsDir
            Copy-Item $pdb $SymbolsDir
        } else {
            Write-Host "No PDB for $($file.Name): it stays out of the symbols"
        }
    }
    if (-not (Test-Path (Join-Path $SymbolsDir 'main.pdb'))) {
        throw "There is no main.pdb in ${BinDir}: the build was not made with MU_PACKAGE_SYMBOLS"
    }
}

# The licence texts of the fonts inside main.exe, which carries season1 and MU_SKIN (MU_SKIN_FOLDER off): DejaVu's and
# Lato's ask for their notice in every copy.
function Copy-Licenses([string]$Dir) {
    $cache = Join-Path $BuildDir 'CMakeCache.txt'
    $line = Select-String -Path $cache -Pattern '^MU_SKIN:[A-Z]+=(.*)$' | Select-Object -First 1
    if (-not $line) {
        throw "There is no MU_SKIN in ${cache}: the configure did not run"
    }
    $skins = @('season1', $line.Matches[0].Groups[1].Value.Trim()) | Where-Object { $_ } | Select-Object -Unique
    foreach ($skin in $skins) {
        $folder = Join-Path $Repo "Client\assets\Interface\skins\$skin"
        # Google Fonts gives its licence as OFL.txt.
        $texts = @(Get-ChildItem $folder -File | Where-Object { $_.Name -match 'LICENSE|^OFL' })
        $fonts = @(Get-ChildItem $folder -File | Where-Object { $_.Extension -in '.ttf', '.otf' })
        if ($fonts -and -not $texts) {
            throw "The skin $skin has fonts and no licence text in $folder"
        }
        if ($texts) {
            $target = Join-Path $Dir "licenses\$skin"
            New-Item -ItemType Directory -Force $target | Out-Null
            $texts | Copy-Item -Destination $target
        }
    }
}

function New-Package {
    $name = Get-PackageName
    $packageRoot = Join-Path $Repo 'build\package'
    $dir = Join-Path $packageRoot $name
    $zip = "$dir.zip"
    $symbolsDir = Join-Path $packageRoot 'symbols'
    $versionFile = Join-Path $packageRoot 'symbols-version.txt'
    Write-Step "Package $name"
    foreach ($old in $dir, $zip, $symbolsDir, $versionFile) {
        if (Test-Path $old) {
            Remove-Item -Recurse -Force $old
        }
    }
    New-Item -ItemType Directory -Force $dir | Out-Null

    Copy-WithImports $dir @((Join-Path $BinDir 'main.exe'), (Join-Path $BinDir 'crashpad_handler.exe'))
    if (-not $NoData) {
        Write-Host 'Copying Client\assets\Data...'
        Copy-Item -Recurse $RepoData (Join-Path $dir 'Data')
    }
    Write-ClientIni (Join-Path $dir 'muret-client.ini') 'Data'
    Copy-Licenses $dir

    $version = & (Join-Path $dir 'main.exe') --version
    if ($LASTEXITCODE -ne 0) {
        throw "main.exe --version failed in the package (exit code $LASTEXITCODE): a DLL may be missing"
    }
    Write-Host $version
    $handlerVersion = & (Join-Path $dir 'crashpad_handler.exe') --version
    if ($LASTEXITCODE -ne 0) {
        throw "crashpad_handler.exe --version failed in the package (exit code $LASTEXITCODE): a DLL may be missing"
    }
    Write-Host $handlerVersion
    Get-ChildItem $dir -File | Format-Table -AutoSize Name, Length | Out-Host

    Copy-Symbols $dir $symbolsDir
    [System.IO.File]::WriteAllText($versionFile, (Get-CrashVersion), (New-Object System.Text.UTF8Encoding $false))

    New-Zip $dir $zip
    return $zip
}

function New-Zip([string]$Dir, [string]$Zip) {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [System.IO.Compression.ZipFile]::CreateFromDirectory($Dir, $Zip,
        [System.IO.Compression.CompressionLevel]::Optimal, $true)
}

# What the graphics tests read from the repo (RepoDir() of Client/tests/support/GoldenDir.h), in the same places under
# repo\. Data is not there: run-graphics-tests.ps1 links the one it is given.
function Copy-RepoFolders([string]$Dir) {
    $recorded = @(Get-ChildItem -Directory (Join-Path $Repo 'Client\tests\data') |
        ForEach-Object { "Client\tests\data\$($_.Name)" })
    $folders = @('Client\assets\Interface', 'Client\src\engine\Render\Gpu\Shaders',
        'Client\tests\characterization\scenes', 'Client\tests\gui\data') + $recorded
    foreach ($folder in $folders) {
        $parent = Join-Path $Dir (Split-Path -Parent $folder)
        New-Item -ItemType Directory -Force $parent | Out-Null
        Copy-Item -Recurse (Join-Path $Repo $folder) $parent
    }
}

# The programs graphics_tests built (graphics-tests-<config>.txt, written by Client/tests/CMakeLists.txt), their DLLs,
# the folders of the repo they read and run-graphics-tests.ps1 with its .cmd. Each program lists its tests once in the
# package, which fails if a DLL is missing there.
function New-GraphicsTestsPackage {
    $list = Join-Path $BuildDir "graphics-tests-$Config.txt"
    if (-not (Test-Path $list)) {
        throw "There is no ${list}: the configure did not write it"
    }
    $programs = @(Get-Content $list | Where-Object { $_ } | ForEach-Object { [System.IO.Path]::GetFullPath($_) })
    $name = Get-PackageName 'muret-graphics-tests'
    $dir = Join-Path $Repo "build\package\$name"
    $zip = "$dir.zip"
    Write-Step "Package $name ($($programs.Count) test programs)"
    foreach ($old in $dir, $zip) {
        if (Test-Path $old) {
            Remove-Item -Recurse -Force $old
        }
    }
    New-Item -ItemType Directory -Force $dir | Out-Null

    Copy-WithImports $dir $programs
    Copy-RepoFolders (Join-Path $dir 'repo')
    foreach ($script in 'run-graphics-tests.ps1', 'run-graphics-tests.cmd') {
        Copy-Item (Join-Path $PSScriptRoot $script) $dir
    }

    foreach ($program in $programs) {
        $copy = Join-Path $dir (Split-Path -Leaf $program)
        if (-not (Test-Native $copy @('--gtest_list_tests'))) {
            throw "$(Split-Path -Leaf $program) --gtest_list_tests failed in the package: a DLL may be missing"
        }
    }
    Get-ChildItem $dir -File | Format-Table -AutoSize Name, Length | Out-Host

    New-Zip $dir $zip
    return $zip
}

if (-not (Test-Path (Join-Path $Repo 'CMakePresets.json'))) {
    throw "$Repo has no CMakePresets.json: the script must stay in Client\tools\windows"
}
if ($GraphicsTests -and $Config -ne 'Release') {
    throw '-GraphicsTests packages a Release build: the Visual C++ runtime of Debug is not redistributable'
}
if ($Clean -and (Test-Path $BuildDir)) {
    Write-Step "Deleting $BuildDir"
    Remove-Item -Recurse -Force $BuildDir
}

Enter-MsvcShell
Assert-Tools
# The developer shell points VCPKG_ROOT to Visual Studio's own vcpkg, which is not a clone and has no baseline.
$env:VCPKG_ROOT = Initialize-Vcpkg
$env:VCPKG_DISABLE_METRICS = '1'

# The cache entries below are sticky: set them either way, so a build does not keep what an earlier one in the same
# folder chose (the obfuscation layer, a packaged build's version or its skins). -Define goes after the layer's, to win.
$xorRemap = if ($NoObfuscation) { 'OFF' } else { 'ON' }
$configureArgs = @('--preset', $Preset, "-DMU_XOR_REMAP=$xorRemap") + @($Define | ForEach-Object { "-D$_" })
if ($Package) {
    $commit = (& git -C $Repo rev-parse HEAD).Trim()
    $configureArgs += @('-DMU_PACKAGE_SYMBOLS=ON', "-DMU_BUILD_COMMIT=$commit", '-DMU_SKIN_FOLDER=OFF')
} else {
    $configureArgs += @('-DMU_PACKAGE_SYMBOLS=OFF', '-DMU_BUILD_COMMIT=local', '-DMU_SKIN_FOLDER=ON')
}
$buildArgs = @('--build', '--preset', $Preset)
if (-not $Tests) {
    $targets = @()
    if ($Package -or -not $GraphicsTests) {
        $targets += 'Main'
    }
    if ($GraphicsTests) {
        $targets += 'graphics_tests'
    }
    $buildArgs += @('--target') + $targets
}
if ($Jobs -gt 0) {
    $buildArgs += @('--parallel', "$Jobs")
}

Push-Location $Repo
try {
    Write-Step "Configure ($Preset)"
    Invoke-Native cmake $configureArgs
    Write-Step 'Build'
    Invoke-Native cmake $buildArgs
    if ($Tests) {
        if (-not $env:MU_CLIENT_FONT_FILE -and (Test-Path $FontFile)) {
            $env:MU_CLIENT_FONT_FILE = $FontFile
        }
        Write-Step 'Tests'
        Invoke-Native ctest @('--preset', $Preset, '--parallel', "$env:NUMBER_OF_PROCESSORS")
    }
} finally {
    Pop-Location
}

$exe = Join-Path $BinDir 'main.exe'
$devIni = Join-Path $BuildDir 'muret-client.ini'
if (-not (Test-Path $devIni)) {
    Write-ClientIni $devIni $RepoData
}
Write-Step 'Done'
if (Test-Path $exe) {
    Write-Host "main.exe: $exe"
    Write-Host "Run it with the repo's Data: & ""$exe"" --config ""$devIni"""
}
if ($Package) {
    $zip = New-Package
    Write-Host "Package: $zip"
}
if ($GraphicsTests) {
    $zip = New-GraphicsTestsPackage
    Write-Host "Graphics tests package: $zip"
}
