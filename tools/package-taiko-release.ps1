param(
    [Parameter(Mandatory = $true)][string]$PortAudioSource,
    [Parameter(Mandatory = $true)][string]$ASIOSDKRoot,
    [string]$Executable,
    [string]$BinaryDirectory,
    [string]$OutputDirectory
)

$ErrorActionPreference = 'Stop'
$repositoryRoot = Split-Path $PSScriptRoot -Parent
if (!$BinaryDirectory) { $BinaryDirectory = Join-Path $repositoryRoot 'bin' }
if (!$OutputDirectory) { $OutputDirectory = Join-Path $repositoryRoot 'release-artifacts' }
$binaryPath = (Resolve-Path -LiteralPath $BinaryDirectory).Path
if (!$Executable) { $Executable = Join-Path $binaryPath 'pcsx2-qt.exe' }
$executablePath = (Resolve-Path -LiteralPath $Executable).Path
$portAudioPath = (Resolve-Path -LiteralPath $PortAudioSource).Path
$portAudioBinary = Join-Path $repositoryRoot 'build-latency-runtime-gpl\portaudio.dll'
$sdkPath = (Resolve-Path -LiteralPath $ASIOSDKRoot).Path
$outputPath = [IO.Path]::GetFullPath($OutputDirectory)
$stagingPath = Join-Path $outputPath 'PCSX2x6-Taiko-v0.1.0-windows-x64'
$asioSourcePath = Join-Path $outputPath 'PCSX2x6-Taiko-v0.1.0-asio-source'
foreach ($required in @('pcsx2-qt.exe', 'portaudio.dll', 'Qt6Core.dll', 'Qt6Widgets.dll', 'SDL3.dll')) {
    if (!(Test-Path -LiteralPath (Join-Path $binaryPath $required))) { throw "Missing runtime: $required" }
}
if (!(Test-Path -LiteralPath $portAudioBinary)) { throw 'Build the GPLv3 ASIO PortAudio runtime first.' }
if (!([IO.File]::ReadAllText((Join-Path $sdkPath 'LICENSE.txt')).Contains('General Public License (GPL) Version 3'))) {
    throw 'Use the GPLv3 option of ASIO SDK 2.3.4 or later for this release.'
}
$changes = @(git -C $repositoryRoot status --porcelain --untracked-files=normal)
if ($LASTEXITCODE -ne 0 -or $changes.Count) { throw 'Commit the release sources before packaging.' }
$commit = (git -C $repositoryRoot rev-parse HEAD).Trim()
if ($LASTEXITCODE -ne 0) { throw 'Cannot resolve release commit.' }
foreach ($destination in @($stagingPath, $asioSourcePath)) {
    if (Test-Path -LiteralPath $destination) { throw "Output already exists: $destination" }
    New-Item -ItemType Directory -Path $destination -Force | Out-Null
}
Copy-Item -LiteralPath $executablePath -Destination (Join-Path $stagingPath 'pcsx2-qt.exe')
foreach ($required in @('qt.conf')) {
    Copy-Item -LiteralPath (Join-Path $binaryPath $required) -Destination $stagingPath
}
Get-ChildItem -LiteralPath $binaryPath -File -Filter '*.dll' | Where-Object { $_.Name -ne 'portaudio.dll' } | Copy-Item -Destination $stagingPath
Copy-Item -LiteralPath $portAudioBinary -Destination (Join-Path $stagingPath 'portaudio.dll')
foreach ($directory in @('D3D12', 'QtPlugins', 'resources', 'translations', 'docs', 'utils')) {
    Copy-Item -LiteralPath (Join-Path $binaryPath $directory) -Destination $stagingPath -Recurse
}
Get-ChildItem -LiteralPath $stagingPath -Recurse -File -Filter '*.pdb' | Remove-Item
New-Item -ItemType File -Path (Join-Path $stagingPath 'portable.txt') | Out-Null
$iniPath = Join-Path $stagingPath 'inis'
New-Item -ItemType Directory -Path $iniPath | Out-Null
$preset = @'
[UI]
SettingsVersion = 1
SetupWizardIncomplete = true

[SPU2/Output]
Backend = ASIO
DeviceName = ASIO4ALL v2
ASIOBufferFrames = 128
SyncMode = LowLatency
ExpansionMode = Disabled
LowLatencyBufferMS = 10
OutputLatencyMS = 10

[JVS]
DrumPulseFrames = 1

[EmuCore/GS]
VsyncQueueSize = 1

[AutoUpdater]
CheckAtStartup = false
'@
[IO.File]::WriteAllText((Join-Path $iniPath 'PCSX2.ini'), $preset, [Text.UTF8Encoding]::new($false))
Copy-Item -LiteralPath (Join-Path $repositoryRoot 'docs\RELEASE_TAIKO_v0.1.0.md') -Destination (Join-Path $stagingPath 'README-Taiko.md')
Copy-Item -LiteralPath (Join-Path $repositoryRoot 'docs\TAIKO_LOW_LATENCY.md') -Destination (Join-Path $stagingPath 'docs')
$licensesPath = Join-Path $stagingPath 'licenses'
New-Item -ItemType Directory -Path $licensesPath | Out-Null
Copy-Item -LiteralPath (Join-Path $repositoryRoot 'COPYING.GPLv3') -Destination $licensesPath
Copy-Item -LiteralPath (Join-Path $portAudioPath 'LICENSE.txt') -Destination (Join-Path $licensesPath 'PortAudio-LICENSE.txt')
Copy-Item -LiteralPath (Join-Path $sdkPath 'LICENSE.txt') -Destination (Join-Path $licensesPath 'ASIO-SDK-LICENSE.txt')
Copy-Item -LiteralPath (Join-Path $sdkPath 'host\asiodrivers.cpp') -Destination (Join-Path $licensesPath 'ASIO-SDK-helpers.txt')
Copy-Item -LiteralPath (Join-Path $sdkPath 'Steinberg ASIO Usage Guidelines.pdf') -Destination $licensesPath
$executableHash = (Get-FileHash -LiteralPath (Join-Path $stagingPath 'pcsx2-qt.exe') -Algorithm SHA256).Hash
$audioHash = (Get-FileHash -LiteralPath (Join-Path $stagingPath 'portaudio.dll') -Algorithm SHA256).Hash
$buildInfo = @"
PCSX2x6 Taiko Fork v0.1.0 / Windows x64 Release
Source: https://github.com/TNTfish/pcsx2x6
Tag: taiko-v0.1.0
Commit: $commit
Emulator license: GPL-3.0-or-later
PortAudio: 19.7.0, MIT-style license
ASIO SDK: 2.3.4, GPLv3 option (helpers retain their embedded BSD-style licenses)
ASIO is a trademark and software of Steinberg Media Technologies GmbH.
Build: Visual Studio 2022 / MSVC 19.44 / Qt 6.12.1
Full dependency source/build recipes: .github/workflows/scripts/windows/build-dependencies.bat
ASIO dependency sources: PCSX2x6-Taiko-v0.1.0-asio-source.zip in the same release
pcsx2-qt.exe SHA256: $executableHash
portaudio.dll SHA256: $audioHash
"@
[IO.File]::WriteAllText((Join-Path $stagingPath 'BUILD-INFO.txt'), $buildInfo, [Text.UTF8Encoding]::new($false))
$archivePath = Join-Path $outputPath 'PCSX2x6-Taiko-v0.1.0-windows-x64.zip'
Compress-Archive -Path (Join-Path $stagingPath '*') -DestinationPath $archivePath -CompressionLevel Optimal
$portAudioDestination = Join-Path $asioSourcePath 'portaudio-19.7.0'
New-Item -ItemType Directory -Path $portAudioDestination | Out-Null
Get-ChildItem -LiteralPath $portAudioPath -Force | Where-Object { $_.Name -notin @('build', '.git') } | Copy-Item -Destination $portAudioDestination -Recurse
Copy-Item -LiteralPath $sdkPath -Destination (Join-Path $asioSourcePath 'ASIOSDK') -Recurse
Copy-Item -LiteralPath (Join-Path $repositoryRoot 'tools\build-asio.ps1') -Destination $asioSourcePath
Copy-Item -LiteralPath (Join-Path $repositoryRoot 'COPYING.GPLv3') -Destination $asioSourcePath
$asioArchivePath = Join-Path $outputPath 'PCSX2x6-Taiko-v0.1.0-asio-source.zip'
Compress-Archive -Path (Join-Path $asioSourcePath '*') -DestinationPath $asioArchivePath -CompressionLevel Optimal
$sourceArchivePath = Join-Path $outputPath 'PCSX2x6-Taiko-v0.1.0-source.tar.gz'
git -C $repositoryRoot archive --format=tar.gz "--output=$sourceArchivePath" --prefix=PCSX2x6-Taiko-v0.1.0/ $commit
if ($LASTEXITCODE -ne 0) { throw 'Source archive failed.' }
$hashes = foreach ($asset in @($archivePath, $sourceArchivePath, $asioArchivePath)) {
    (Get-FileHash -LiteralPath $asset -Algorithm SHA256).Hash.ToLowerInvariant() + '  ' + [IO.Path]::GetFileName($asset)
}
[IO.File]::WriteAllLines((Join-Path $outputPath 'SHA256SUMS.txt'), $hashes, [Text.UTF8Encoding]::new($false))
Write-Output $archivePath
Write-Output $sourceArchivePath
Write-Output $asioArchivePath
