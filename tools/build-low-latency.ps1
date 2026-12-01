param(
    [string]$Dependencies,
    [string]$BuildDirectory,
    [string]$PortAudioLibrary,
    [ValidateRange(1, 32)][int]$Parallel = 8
)

$ErrorActionPreference = 'Stop'
$repositoryRoot = Split-Path $PSScriptRoot -Parent
if (!$Dependencies) { $Dependencies = Join-Path $repositoryRoot 'deps' }
if (!$BuildDirectory) { $BuildDirectory = Join-Path $repositoryRoot 'build-release' }
if (!$PortAudioLibrary) { $PortAudioLibrary = Join-Path $repositoryRoot 'build-latency-runtime-gpl\portaudio.dll' }
$dependencyPath = (Resolve-Path -LiteralPath $Dependencies).Path
if (!(Test-Path -LiteralPath (Join-Path $dependencyPath 'include\zlib.h'))) {
    throw 'Extract the PCSX2 Windows development dependencies into deps first.'
}
if (!(Test-Path -LiteralPath $PortAudioLibrary)) {
    throw 'Build the ASIO PortAudio runtime with tools/build-asio.ps1 first, or provide -PortAudioLibrary.'
}
$cmakeCommand = Get-Command cmake -ErrorAction SilentlyContinue
if ($cmakeCommand) {
    $cmakePath = $cmakeCommand.Source
} else {
    $locator = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $installation = & $locator -latest -products '*' -property installationPath
    $cmakePath = Join-Path $installation 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
}
if (!(Test-Path -LiteralPath $cmakePath)) { throw 'Install the Visual Studio C++ and CMake tools.' }
& $cmakePath -S $repositoryRoot -B $BuildDirectory -G 'Visual Studio 17 2022' -A x64 `
    "-DCMAKE_PREFIX_PATH=$dependencyPath" '-DCMAKE_BUILD_TYPE=Release' `
    '-DENABLE_TESTS=ON' '-DDISABLE_ADVANCE_SIMD=ON' '-DBUNDLE_EMOJI_FONT=OFF'
if ($LASTEXITCODE -ne 0) { throw 'Emulator configuration failed.' }
$previousCompilerOptions = $env:CL
try {
    $env:CL = "$previousCompilerOptions /MP$Parallel"
    & $cmakePath --build $BuildDirectory --config Release --parallel $Parallel
    if ($LASTEXITCODE -ne 0) { throw 'Emulator build failed.' }
} finally {
    $env:CL = $previousCompilerOptions
}
& $cmakePath --install $BuildDirectory --config Release
if ($LASTEXITCODE -ne 0) { throw 'Runtime deployment failed.' }
Copy-Item -LiteralPath $PortAudioLibrary -Destination (Join-Path $repositoryRoot 'bin\portaudio.dll') -Force
$portableMarker = Join-Path $repositoryRoot 'bin\portable.txt'
if (!(Test-Path -LiteralPath $portableMarker)) {
    New-Item -ItemType File -Path $portableMarker | Out-Null
}
Write-Output (Join-Path $repositoryRoot 'bin\pcsx2-qt.exe')
