# SPDX-License-Identifier: Apache-2.0
#
# stage.ps1: builds FrostIDE (Release or RelWithDebInfo) and stages a folder that runs on its own
# (W1, ADR 0044): frost.exe, frost_app.dll and the frost-dbgeng-dap.exe sidecar, the crash handler,
# the baked resources, the Qt
# runtime windeployqt picks for frost_app.dll, the .NET Framework ProjectHost (which uses installed
# Visual Studio MSBuild), and the platform plugins (including the build's offscreen
# plugin too, for --selftest), and the licence files (LICENSE, NOTICE, the vendored sources'
# LICENSE files under licenses\). Release and RelWithDebInfo (and Debug with -BundleTools) also
# bundle the pinned clangd with its resource directory, lldb-dap, LuaLS (ADR 0079), the managed
# language server and the managed debugger; a missing one fails the stage (FND-13). Next to the
# folder, <Destination>-symbols.zip holds the IDE and updater images with the PDBs whose GUID and
# age match them (tools/symbolize.py archive; symbolize.py --symbol-archive reads it). Windows only;
# tools/stage.sh stages a Linux build.
# AddressSanitizer builds also carry the pinned runtime DLL, checked against the build's sidecar.
#
# Every check that can fail on the inputs (the build tree, the ProjectHost, the resources, the HTTPS
# backend, the dependency notices, the bundled tools, the PDB identities of frost.exe,
# frost_app.dll and frost-dbgeng-dap.exe) runs before the destination is touched. A failure after
# that, whether a check of
# the staged folder or an unexpected cmdlet error (a locked or unreadable file, a full disk: the
# script-scope trap), removes the destination and symbol archive this run created, so a failed
# stage never leaves a partial folder behind (R0-close item 7).
#
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools\stage.ps1 -Destination E:\FrostBuilds\preview\x
#              -QtSourceArchive <pinned-qtbase-source.tar.xz>
#              [-Config Release|RelWithDebInfo] [-BuildDir build\win-clangcl] [-Jobs 6] [-SkipBuild] [-Force]
#              [-Python <python.exe>] [-BundleTools]
#
# -Python defaults to the SDK's (E:\sdk\py\Scripts\python.exe), which runs tools/symbolize.py.
# -ManagedServerDir and -ManagedDebugDir default to FROST_MANAGED_SERVER_DIR and FROST_MANAGED_DEBUG_DIR
# when those are set, else to this machine's reviewed builds under E:\FrostBuilds.
# The destination and its symbol archive must not exist (or the folder be empty); -Force replaces
# them. -SkipBuild stages what the build
# tree already holds (also -Config Debug, which the script's test uses). -WinDeployQt overrides the
# windeployqt.exe of the pinned Qt (E:\sdk\qt\<version>\msvc2022_64\bin, sdk\sdk.lock.json). The
# script then checks that the folder holds frost.exe, frost_app.dll and Qt's Windows platform
# plugin, and exits with 1 if anything failed. Smoke test of a staged folder: frost.exe --selftest
# (offscreen; exit status 0 when every check passed).

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Destination,
    [ValidateSet('Release', 'RelWithDebInfo', 'Debug')][string]$Config = 'Release',
    [string]$BuildDir = '',
    [int]$Jobs = 0,
    [string]$SdkRoot = 'E:\sdk',
    [string]$WinDeployQt = '',
    [string]$QtSourceArchive = '',
    [string]$ManagedServerDir = $(if ($env:FROST_MANAGED_SERVER_DIR) { $env:FROST_MANAGED_SERVER_DIR }
        else { Join-Path $SdkRoot 'roslyn' }),
    [string]$ManagedDebugDir = $(if ($env:FROST_MANAGED_DEBUG_DIR) { $env:FROST_MANAGED_DEBUG_DIR }
        else { 'E:\FrostBuilds\managed-debug\installed-app-v13\FrostManagedDebug' }),
    [string]$Python = '',
    [switch]$BundleTools,
    [switch]$SkipBuild,
    [switch]$Force
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
if (-not $BuildDir) { $BuildDir = Join-Path $repoRoot 'build\win-clangcl' }
$BuildDir = [System.IO.Path]::GetFullPath($BuildDir)
$Destination = [System.IO.Path]::GetFullPath($Destination)

# What this run created, removed again by Fail (no partial stage survives a failure). Step 2 sets
# them: the destination (emptied rather than removed when the caller made it, empty, beforehand)
# and the symbol archive. Every path is literal, so a destination with [ or ] in its name is
# cleaned like any other.
$script:ownedDestination = $null
$script:destinationExisted = $false
$script:ownedArchive = $null
function Fail([string]$message) {
    Write-Host "stage: FAIL $message"
    $destination = $script:ownedDestination
    if ($destination -and (Test-Path -LiteralPath $destination)) {
        if ($script:destinationExisted) {
            Get-ChildItem -LiteralPath $destination -Force -ErrorAction SilentlyContinue |
                Remove-Item -Recurse -Force -ErrorAction SilentlyContinue
            if (@(Get-ChildItem -LiteralPath $destination -Force -ErrorAction SilentlyContinue).Count -gt 0) {
                Write-Host "stage: could not empty the partial $destination"
            }
            else { Write-Host "stage: emptied the partial $destination" }
        }
        else {
            Remove-Item -LiteralPath $destination -Recurse -Force -ErrorAction SilentlyContinue
            if (Test-Path -LiteralPath $destination) { Write-Host "stage: could not remove the partial $destination" }
            else { Write-Host "stage: removed the partial $destination" }
        }
    }
    $archive = $script:ownedArchive
    if ($archive -and (Test-Path -LiteralPath $archive)) {
        Remove-Item -LiteralPath $archive -Force -ErrorAction SilentlyContinue
        if (Test-Path -LiteralPath $archive) { Write-Host "stage: could not remove the partial $archive" }
        else { Write-Host "stage: removed the partial $archive" }
    }
    exit 1
}

# Any terminating error ($ErrorActionPreference is Stop, so every failed cmdlet) goes through Fail,
# which cleans up and exits with 1. A trap covers the whole script scope wherever it is written.
trap {
    Fail ("unexpected error at line {0}: {1}" -f $_.InvocationInfo.ScriptLineNumber, $_.Exception.Message)
}

# Release staging must include source and notices. Debug remains useful for local
# fixture/preview checks; supply the archive there too when preparing a package.
if ($Config -ne 'Debug' -and -not $QtSourceArchive) {
    Fail '-QtSourceArchive is required for Release/RelWithDebInfo packaging'
}
if ($QtSourceArchive -and -not (Test-Path -LiteralPath $QtSourceArchive -PathType Leaf)) {
    Fail 'the Qt source archive does not exist'
}

$lock = Get-Content -Raw -Path (Join-Path $repoRoot 'sdk\sdk.lock.json') | ConvertFrom-Json
# The pinned Qt's windeployqt, unless one was given.
if (-not $WinDeployQt) {
    $WinDeployQt = Join-Path $SdkRoot "qt\$($lock.qt.version)\msvc2022_64\bin\windeployqt.exe"
}
if (-not [System.IO.Path]::IsPathRooted($WinDeployQt) -or -not (Test-Path -LiteralPath $WinDeployQt)) {
    Fail "no windeployqt at $WinDeployQt"
}

# 1. Build the program (frost.exe builds frost_app.dll and copies the handler and plugins).
if (-not $SkipBuild) {
    if ($Config -eq 'Debug') { Fail '-Config Debug is for -SkipBuild only; stage Release or RelWithDebInfo' }
    . (Join-Path $PSScriptRoot 'env.ps1') -SdkRoot $SdkRoot | Out-Null
    $previous = $ErrorActionPreference
    $ErrorActionPreference = 'Continue' # cmake writes warnings to stderr.
    if (-not (Test-Path -LiteralPath (Join-Path $BuildDir 'build.ninja'))) {
        Push-Location $repoRoot
        try { $out = & cmake --preset win-clangcl 2>&1; $code = $LASTEXITCODE } finally { Pop-Location }
        if ($code -ne 0) { $out | Select-Object -Last 30 | ForEach-Object { Write-Host $_ }; Fail 'configure failed' }
    }
    $buildArgs = @('--build', $BuildDir, '--config', $Config, '--target', 'frost')
    if ($Jobs -gt 0) { $buildArgs += @('-j', "$Jobs") }
    $out = & cmake @buildArgs 2>&1
    $code = $LASTEXITCODE
    $ErrorActionPreference = $previous
    if ($code -ne 0) { $out | Select-Object -Last 40 | ForEach-Object { Write-Host $_ }; Fail "the $Config build failed" }
    Write-Host "stage: built frost ($Config)"
}

$binDir = Join-Path $BuildDir "src\app\$Config"
foreach ($name in @('frost.exe', 'frost-clang.exe', 'frost-analyzer.exe', 'frost_app.dll', 'frost-dbgeng-dap.exe', 'frost-update-apply.exe', 'crashpad_handler.exe', 'frostide-mcp.exe', 'frost-snapshot-validator.exe', 'frost_held_read.exe', 'conpty.dll', 'OpenConsole.exe')) {
    if (-not (Test-Path -LiteralPath (Join-Path $binDir $name))) { Fail "the build tree has no $name in $binDir" }
}
$visualizers = Join-Path $binDir 'visualizers'
if (-not (Test-Path -LiteralPath (Join-Path $visualizers 'FrostCommon.natvis') -PathType Leaf)) { Fail 'the built visualizer pack is missing' }
$projectHost = Join-Path $binDir 'project-host'
foreach ($name in @('ProjectHostVsProbe.exe', 'ProjectHostVsProbe.exe.config')) {
    if (-not (Test-Path -LiteralPath (Join-Path $projectHost $name))) { Fail "the build tree has no ProjectHost $name" }
}
$resources = Join-Path $binDir 'resources'
if (-not (Test-Path -LiteralPath $resources)) { Fail "the build tree has no resources in $binDir" }
$unityPackage = Join-Path $repoRoot 'integrations\unity\com.frostide.editor'
if (-not (Test-Path -LiteralPath $unityPackage -PathType Container)) { Fail "the repository has no Unity package at $unityPackage" }
# Qt's default plugin selection adds optional image formats, styles and network backends; step 4
# copies only the reviewed platform and system TLS backends from our build output.
$tlsPlugin = if ($Config -eq 'Debug') { 'qschannelbackendd.dll' } else { 'qschannelbackend.dll' }
$tlsSource = Join-Path (Join-Path $binDir 'tls') $tlsPlugin
if (-not (Test-Path -LiteralPath $tlsSource)) { Fail "the build has no HTTPS backend: $tlsSource" }

# The dependency notices (step 5). The overlay's Microsoft MIT notice covers the port recipe, not
# the linked sodium library, so the actual upstream ISC notice comes from this build's installed prefix.
$cachePath = Join-Path $BuildDir 'CMakeCache.txt'
if (-not (Test-Path -LiteralPath $cachePath)) { Fail 'no CMake cache for dependency notice provenance' }
$cacheText = Get-Content -Raw -LiteralPath $cachePath
$asanRuntime = $null
$asanRuntimeHash = $null
$sanitizerMatch = [regex]::Match($cacheText, '(?m)^FROST_SANITIZE:[^=]+=([^\r\n]*)')
if ($sanitizerMatch.Success -and (($sanitizerMatch.Groups[1].Value -split ';') -contains 'address')) {
    # CMake copies this exact pinned runtime beside instrumented binaries. Do not infer its
    # provenance from PATH or copy an arbitrary sidecar with the same DLL name.
    $llvmMajor = ($lock.windows.llvm.version -split '\.')[0]
    $asanName = 'clang_rt.asan_dynamic-x86_64.dll'
    $asanRuntime = Join-Path $SdkRoot "llvm-$($lock.windows.llvm.version)\lib\clang\$llvmMajor\lib\windows\$asanName"
    if (-not (Test-Path -LiteralPath $asanRuntime -PathType Leaf)) { Fail "missing pinned ASan runtime: $asanRuntime" }
    $buildAsanRuntime = Join-Path $binDir $asanName
    if (-not (Test-Path -LiteralPath $buildAsanRuntime -PathType Leaf)) { Fail "missing build ASan runtime: $buildAsanRuntime" }
    $asanRuntimeHash = (Get-FileHash -LiteralPath $asanRuntime -Algorithm SHA256).Hash
    if ((Get-FileHash -LiteralPath $buildAsanRuntime -Algorithm SHA256).Hash -ne $asanRuntimeHash) {
        Fail 'the build ASan runtime differs from the pinned SDK runtime'
    }
}
$installedMatch = [regex]::Match($cacheText, '(?m)^VCPKG_INSTALLED_DIR:[^=]+=([^\r\n]+)')
$tripletMatch = [regex]::Match($cacheText, '(?m)^VCPKG_TARGET_TRIPLET:[^=]+=([a-zA-Z0-9_-]+)\r?$')
if (-not $installedMatch.Success -or -not $tripletMatch.Success -or
    -not [System.IO.Path]::IsPathRooted($installedMatch.Groups[1].Value)) {
    Fail 'no absolute installed prefix and target triplet for dependency notices'
}
$sodiumNotice = Join-Path $installedMatch.Groups[1].Value ($tripletMatch.Groups[1].Value + '/share/libsodium/copyright')
if (-not (Test-Path -LiteralPath $sodiumNotice -PathType Leaf)) { Fail 'missing upstream libsodium copyright notice' }
if ($QtSourceArchive) {
    $packagingPython = Join-Path $SdkRoot 'py\Scripts\python.exe'
    if (-not (Test-Path -LiteralPath $packagingPython -PathType Leaf)) { Fail 'packaging requires the SDK Python' }
}

# The bundled tools must all be there (FND-13): a stage without one would ship a feature that
# cannot work, so a missing tool fails here, before the destination is touched.
$bundle = $Config -ne 'Debug' -or $BundleTools
$llvmMajor = ($lock.windows.llvm.version -split '\.')[0]
$llvmRel = "llvm-$($lock.windows.llvm.version)"
$clangdSource = Join-Path $SdkRoot "$llvmRel\bin\clangd.exe"
$clangTidySource = Join-Path $SdkRoot "$llvmRel\bin\clang-tidy.exe"
$scanDepsSource = Join-Path $SdkRoot "$llvmRel\bin\clang-scan-deps.exe"
$coverageTools = @('llvm-cov.exe', 'llvm-profdata.exe', 'llvm-readobj.exe')
$clangIncludeSource = Join-Path $SdkRoot "$llvmRel\lib\clang\$llvmMajor\include"
$lldbRel = "lldb-$($lock.windows.lldb.version)"
$lldbSourceDir = Join-Path $SdkRoot "$lldbRel\bin"
$lldbFiles = @('lldb-dap.exe', 'liblldb.dll', 'lldb-argdumper.exe')
$lualsRel = "luals-$($lock.windows.luals.version)"
if (-not $Python) { $Python = Join-Path $SdkRoot 'py\Scripts\python.exe' }
if (-not [System.IO.Path]::IsPathRooted($Python) -or -not (Test-Path -LiteralPath $Python -PathType Leaf)) {
    Fail "no Python at $Python for staging (-Python)"
}
$lualsStage = Join-Path $PSScriptRoot 'stage_luals.py'
if ($bundle) {
    if (-not (Test-Path -LiteralPath $scanDepsSource -PathType Leaf)) { Fail "missing bundled clang-scan-deps: $scanDepsSource" }
    foreach ($tool in $coverageTools) {
        $path = Join-Path $SdkRoot "$llvmRel\bin\$tool"
        if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { Fail "missing bundled LLVM coverage tool: $path" }
    }
    if (-not (Test-Path -LiteralPath $clangdSource -PathType Leaf)) { Fail "missing bundled clangd: $clangdSource" }
    if (-not (Test-Path -LiteralPath $clangTidySource -PathType Leaf)) { Fail "missing bundled clang-tidy: $clangTidySource" }
    if (-not (Test-Path -LiteralPath $clangIncludeSource -PathType Container)) {
        Fail "missing bundled clangd resource directory: $clangIncludeSource"
    }
    foreach ($lldbFile in $lldbFiles) {
        $path = Join-Path $lldbSourceDir $lldbFile
        if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { Fail "missing bundled lldb-dap file: $path" }
    }
    & $Python -I $lualsStage --repo $repoRoot --sdk $SdkRoot --platform windows
    if ($LASTEXITCODE -ne 0) { Fail "cannot verify bundled LuaLS archive (tools\bootstrap.ps1 -Only luals)" }
    if (-not $ManagedServerDir -or -not (Test-Path -LiteralPath (Join-Path $ManagedServerDir 'FrostRoslynHost.dll') -PathType Leaf)) {
        Fail "missing bundled managed language server: no FrostRoslynHost.dll in '$ManagedServerDir'"
    }
    if (-not $ManagedDebugDir -or -not (Test-Path -LiteralPath (Join-Path $ManagedDebugDir 'adapter\netcoredbg.exe') -PathType Leaf)) {
        Fail "missing bundled managed debugger: no adapter\netcoredbg.exe in '$ManagedDebugDir'"
    }
}

# The symbol archive goes next to the stage (FND-13), written by tools/symbolize.py.
$symbolArchive = $Destination.TrimEnd('\', '/') + '-symbols.zip'
$requiredSymbolImages = @(
    'frost.exe', 'frost_app.dll', 'frost-clang.exe', 'frost-analyzer.exe',
    'frost-dbgeng-dap.exe', 'frost-update-apply.exe', 'frostide-mcp.exe',
    'frost-snapshot-validator.exe', 'frost_held_read.exe'
)
$requireSymbolArgs = @()
foreach ($image in $requiredSymbolImages) { $requireSymbolArgs += @('--require', $image) }

# The PDB identities, before the destination is touched: the staged IDE images are
# copies of the build tree's, so a stale or missing PDB fails here (step 7 writes the archive).
$previous = $ErrorActionPreference
$ErrorActionPreference = 'Continue'
$out = & $Python -I (Join-Path $PSScriptRoot 'symbolize.py') archive --stage $binDir --pdb-dir $binDir `
    --check @requireSymbolArgs 2>&1
$code = $LASTEXITCODE
$ErrorActionPreference = $previous
if ($code -ne 0) {
    $out | ForEach-Object { Write-Host "stage: symbols: $_" }
    Fail "the build tree's IDE images have no matching PDBs ($code)"
}

# The build's Lua runtime is source-pinned and already paired with its API DLL and notice.
foreach ($name in @('lua54\lua.exe', 'lua54\lua54.dll', 'licenses\Lua\lua.h')) {
    if (-not (Test-Path -LiteralPath (Join-Path $binDir $name) -PathType Leaf)) { Fail "missing standalone Lua runtime: $name" }
}
# 2. A fresh destination (and symbol archive).
if (Test-Path -LiteralPath $Destination) {
    $existing = @(Get-ChildItem -LiteralPath $Destination -Force)
    if ($existing.Count -gt 0) {
        if (-not $Force) { Fail "$Destination is not empty (use -Force to replace it)" }
        Remove-Item -LiteralPath $Destination -Recurse -Force
    }
}
if (Test-Path -LiteralPath $symbolArchive) {
    if (-not $Force) { Fail "$symbolArchive exists (use -Force to replace it)" }
    Remove-Item -LiteralPath $symbolArchive -Force
}
# An empty folder that was already there is emptied again on failure rather than removed. The
# ownership is recorded before New-Item, so a failure of New-Item itself is cleaned up too.
$script:destinationExisted = Test-Path -LiteralPath $Destination
$script:ownedDestination = $Destination
$script:ownedArchive = $symbolArchive
if (-not $script:destinationExisted) { [void][System.IO.Directory]::CreateDirectory($Destination) }


Copy-Item -LiteralPath (Join-Path $binDir 'lua54') -Destination $Destination -Recurse
New-Item -ItemType Directory -Force -Path (Join-Path $Destination 'licenses') | Out-Null
Copy-Item -LiteralPath (Join-Path $binDir 'licenses\Lua') -Destination (Join-Path $Destination 'licenses') -Recurse
if (Test-Path -LiteralPath (Join-Path $binDir 'licenses\Lua-FrostIDE') -PathType Container) {
    Copy-Item -LiteralPath (Join-Path $binDir 'licenses\Lua-FrostIDE') -Destination (Join-Path $Destination 'licenses') -Recurse
}
# 3. FrostIDE's own files.
foreach ($name in @('frost.exe', 'frost-clang.exe', 'frost-analyzer.exe', 'frost_app.dll', 'frost-dbgeng-dap.exe', 'frost-update-apply.exe', 'crashpad_handler.exe', 'frostide-mcp.exe', 'frost-snapshot-validator.exe', 'frost_held_read.exe', 'conpty.dll', 'OpenConsole.exe')) {
    Copy-Item -LiteralPath (Join-Path $binDir $name) -Destination $Destination
}
if ($asanRuntime) {
    Copy-Item -LiteralPath $asanRuntime -Destination $Destination
}

$stagedVisualizers = Join-Path $Destination 'visualizers'
New-Item -ItemType Directory -Force -Path $stagedVisualizers | Out-Null
Copy-Item -LiteralPath (Join-Path $visualizers 'FrostCommon.natvis') -Destination $stagedVisualizers
if ((Get-FileHash -LiteralPath (Join-Path $visualizers 'FrostCommon.natvis')).Hash -ne
    (Get-FileHash -LiteralPath (Join-Path $stagedVisualizers 'FrostCommon.natvis')).Hash) { Fail 'the staged visualizer pack differs from the build output' }
$projectHostDestination = Join-Path $Destination 'project-host'
New-Item -ItemType Directory -Force -Path $projectHostDestination | Out-Null
foreach ($name in @('ProjectHostVsProbe.exe', 'ProjectHostVsProbe.exe.config')) {
    Copy-Item -LiteralPath (Join-Path $projectHost $name) -Destination $projectHostDestination
}
foreach ($name in @('ProjectHostVsProbe.exe', 'ProjectHostVsProbe.exe.config')) {
    $sourceHash = (Get-FileHash -LiteralPath (Join-Path $projectHost $name) -Algorithm SHA256).Hash
    $stagedHash = (Get-FileHash -LiteralPath (Join-Path (Join-Path $Destination 'project-host') $name) -Algorithm SHA256).Hash
    if ($sourceHash -ne $stagedHash) { Fail "the staged ProjectHost $name differs from the build output" }
}
if ($Config -ne 'Release') {
    foreach ($name in @('frost.pdb', 'frost_app.pdb', 'frost-clang.pdb', 'frost-analyzer.pdb', 'frost-dbgeng-dap.pdb', 'frost-update-apply.pdb', 'frostide-mcp.pdb', 'frost-snapshot-validator.pdb', 'frost_held_read.pdb')) {
        $pdb = Join-Path $binDir $name
        if (Test-Path -LiteralPath $pdb) { Copy-Item -LiteralPath $pdb -Destination $Destination }
    }
}
Copy-Item -LiteralPath $resources -Destination $Destination -Recurse
# Distribute the original Unity package for explicit installation in a Unity project.
$unityDestination = Join-Path $Destination 'unity'
New-Item -ItemType Directory -Force -Path $unityDestination | Out-Null
Copy-Item -LiteralPath $unityPackage -Destination $unityDestination -Recurse

# 3b. Bundled language servers and debug adapters (clangd, lldb-dap, LuaLS, csharp-ls, netcoredbg +
# PdbGuard), checked before the destination was touched (FND-13).
if ($bundle) {
    $llvmBinDest = Join-Path $Destination "$llvmRel\bin"
    New-Item -ItemType Directory -Force -Path $llvmBinDest | Out-Null
    Copy-Item -LiteralPath $clangdSource -Destination $llvmBinDest -Force
    Copy-Item -LiteralPath $clangTidySource -Destination $llvmBinDest -Force
    Copy-Item -LiteralPath $scanDepsSource -Destination $llvmBinDest -Force
    foreach ($tool in $coverageTools) { Copy-Item -LiteralPath (Join-Path $SdkRoot "$llvmRel\bin\$tool") -Destination $llvmBinDest -Force }
    # Stage only the Clang builtin headers (lib/clang/<major>/include), omitting unused compiler-rt
    # static archives from lib/clang/<major>/lib (ASan runtime DLL staging is handled separately above).
    $clangResourceDest = Join-Path $Destination "$llvmRel\lib\clang\$llvmMajor"
    New-Item -ItemType Directory -Force -Path $clangResourceDest | Out-Null
    Copy-Item -LiteralPath $clangIncludeSource -Destination $clangResourceDest -Recurse -Force
    $lldbBinDest = Join-Path $Destination "$lldbRel\bin"
    New-Item -ItemType Directory -Force -Path $lldbBinDest | Out-Null
    foreach ($lldbFile in $lldbFiles) {
        Copy-Item -LiteralPath (Join-Path $lldbSourceDir $lldbFile) -Destination $lldbBinDest -Force
    }
    # Preserve every vendor file in the pinned archive, independent of generated SDK runtime files.
    $lualsDest = Join-Path $Destination $lualsRel
    & $Python -I $lualsStage --repo $repoRoot --sdk $SdkRoot --platform windows --destination $lualsDest
    if ($LASTEXITCODE -ne 0) { Fail "cannot stage the pinned LuaLS archive" }
    $managedDest = Join-Path $Destination 'roslyn'
    New-Item -ItemType Directory -Force -Path $managedDest | Out-Null
    Copy-Item -Path (Join-Path $ManagedServerDir '*') -Destination $managedDest -Recurse -Force
    $managedDbgDest = Join-Path $Destination 'FrostManagedDebug'
    New-Item -ItemType Directory -Force -Path $managedDbgDest | Out-Null
    Copy-Item -Path (Join-Path $ManagedDebugDir '*') -Destination $managedDbgDest -Recurse -Force
}

# 4. The Qt runtime for frost_app.dll, then the build's platform plugins (offscreen for --selftest).
# --no-svg: icons are baked to raster atlases at build time by tools/icon_baker, the only QtSvg user
# (ADR 0015, "Runtime QtSvg" rejected); frost_app.dll imports no Qt6Svg, and the glacial logo is painted.
$mode = if ($Config -eq 'Debug') { '--debug' } else { '--release' }
$deployArgs = @($mode, '--no-translations', '--no-compiler-runtime', '--no-system-d3d-compiler',
    '--no-system-dxc-compiler', '--no-opengl-sw', '--no-ffmpeg',
    '--no-plugins', '--no-svg', '--dir', $Destination,
    (Join-Path $Destination 'frost_app.dll'))
$previous = $ErrorActionPreference
$ErrorActionPreference = 'Continue'
$out = & $WinDeployQt @deployArgs 2>&1
$code = $LASTEXITCODE
$ErrorActionPreference = $previous
if ($code -ne 0) { $out | Select-Object -Last 30 | ForEach-Object { Write-Host $_ }; Fail "windeployqt failed ($code)" }
$platforms = Join-Path $binDir 'platforms'
if (Test-Path -LiteralPath $platforms) {
    New-Item -ItemType Directory -Force -Path (Join-Path $Destination 'platforms') | Out-Null
    Copy-Item -Path (Join-Path $platforms '*') -Destination (Join-Path $Destination 'platforms') -Force
}
# Plugins are disabled above; the reviewed system TLS backend comes from our build output.
New-Item -ItemType Directory -Force -Path (Join-Path $Destination 'tls') | Out-Null
Copy-Item -LiteralPath $tlsSource -Destination (Join-Path $Destination 'tls') -Force

# 5. Licences: FrostIDE's, and the vendored sources' (NOTICE names them).
foreach ($name in @('LICENSE', 'NOTICE')) {
    Copy-Item -LiteralPath (Join-Path $repoRoot $name) -Destination $Destination
}
$licenses = Join-Path $Destination 'licenses'
New-Item -ItemType Directory -Force -Path $licenses | Out-Null
# The upstream libsodium ISC notice the preflight found in this build's installed prefix.
$stagedSodiumNotice = Join-Path $licenses 'libsodium-copyright.txt'
Copy-Item -LiteralPath $sodiumNotice -Destination $stagedSodiumNotice
if ((Get-FileHash -LiteralPath $sodiumNotice -Algorithm SHA256).Hash -ne
    (Get-FileHash -LiteralPath $stagedSodiumNotice -Algorithm SHA256).Hash) {
    Fail 'the staged libsodium notice differs from the installed upstream notice'
}
$thirdParty = Join-Path $repoRoot 'third_party'
foreach ($file in @(Get-ChildItem -LiteralPath $thirdParty -Recurse -File -Filter 'LICENSE*')) {
    $relative = $file.DirectoryName.Substring($thirdParty.Length).TrimStart('\') -replace '\\', '-'
    $target = Join-Path $licenses ("$relative-$($file.Name)".TrimStart('-'))
    Copy-Item -LiteralPath $file.FullName -Destination $target
}
# LuaLS's MIT licence beside FrostIDE's notices too (it also stays in the LuaLS folder).
if ($bundle) { Copy-Item -LiteralPath (Join-Path $lualsDest 'LICENSE') -Destination (Join-Path $licenses 'luals-LICENSE.txt') }

# 6. The checks.
$plugin = if ($Config -eq 'Debug') { 'platforms\qwindowsd.dll' } else { 'platforms\qwindows.dll' }
foreach ($name in @('frost.exe', 'frost-clang.exe', 'frost-analyzer.exe', 'frost_app.dll', 'frost-dbgeng-dap.exe', 'frost-update-apply.exe', 'crashpad_handler.exe', 'frostide-mcp.exe', 'frost-snapshot-validator.exe', 'frost_held_read.exe', 'conpty.dll', 'OpenConsole.exe', 'LICENSE', 'NOTICE', $plugin)) {
    if (-not (Test-Path -LiteralPath (Join-Path $Destination $name))) { Fail "the staged folder has no $name" }
}
if ((Get-FileHash -LiteralPath $tlsSource -Algorithm SHA256).Hash -ne
    (Get-FileHash -LiteralPath (Join-Path (Join-Path $Destination 'tls') $tlsPlugin) -Algorithm SHA256).Hash) {
    Fail 'the staged HTTPS backend differs from the build output'
}
if ($asanRuntime) {
    $stagedAsanRuntime = Join-Path $Destination $asanName
    if (-not (Test-Path -LiteralPath $stagedAsanRuntime -PathType Leaf)) { Fail 'the staged ASan runtime is missing' }
    if ((Get-FileHash -LiteralPath $stagedAsanRuntime -Algorithm SHA256).Hash -ne $asanRuntimeHash) {
        Fail 'the staged ASan runtime differs from the pinned SDK runtime'
    }
}
# Every staged FrostIDE PE and the ConPTY pair must match the build output byte for byte.
# DbgEng itself is System32-only: no debugger DLL is copied into this allowlisted payload.
foreach ($name in @('frost.exe', 'frost_app.dll', 'frost-clang.exe', 'frost-analyzer.exe', 'frost-dbgeng-dap.exe', 'frost-update-apply.exe', 'frostide-mcp.exe', 'frost-snapshot-validator.exe', 'frost_held_read.exe', 'conpty.dll', 'OpenConsole.exe')) {
    $sourceHash = (Get-FileHash -LiteralPath (Join-Path $binDir $name) -Algorithm SHA256).Hash
    $stagedHash = (Get-FileHash -LiteralPath (Join-Path $Destination $name) -Algorithm SHA256).Hash
    if ($sourceHash -ne $stagedHash) { Fail "the staged $name differs from the build output" }
}
$qtCore = if ($Config -eq 'Debug') { 'Qt6Cored.dll' } else { 'Qt6Core.dll' }
if (-not (Test-Path -LiteralPath (Join-Path $Destination $qtCore))) { Fail "the staged folder has no $qtCore" }
if ($QtSourceArchive) {
    $qtRoot = Split-Path -Parent (Split-Path -Parent $WinDeployQt)
    & $packagingPython (Join-Path $PSScriptRoot 'package_notices.py') --repo $repoRoot --stage $Destination `
        --installed $installedMatch.Groups[1].Value --triplet $tripletMatch.Groups[1].Value `
        --qt-root $qtRoot --qt-source $QtSourceArchive
    if ($LASTEXITCODE -ne 0) { Fail 'dependency source/notice packaging failed' }
}
else {
    Write-Host 'stage: local Debug preview; dependency source/notice packaging was not requested'
}
if ($bundle) {
    foreach ($name in @("$llvmRel\bin\llvm-cov.exe", "$llvmRel\bin\llvm-profdata.exe", "$llvmRel\bin\llvm-readobj.exe", "$llvmRel\bin\clangd.exe", "$llvmRel\bin\clang-tidy.exe", "$llvmRel\bin\clang-scan-deps.exe", "$lldbRel\bin\lldb-dap.exe", "$lualsRel\bin\lua-language-server.exe",
            'roslyn\FrostRoslynHost.dll', 'FrostManagedDebug\adapter\netcoredbg.exe', 'licenses\luals-LICENSE.txt')) {
        if (-not (Test-Path -LiteralPath (Join-Path $Destination $name) -PathType Leaf)) { Fail "the staged folder has no $name" }
    }
}

# 7. The symbol archive: every shipped FrostIDE PE image must have the PDB its RSDS record names,
# with the same GUID and age, in the build tree.
$previous = $ErrorActionPreference
$ErrorActionPreference = 'Continue'
$out = & $Python -I (Join-Path $PSScriptRoot 'symbolize.py') archive --stage $Destination --pdb-dir $binDir `
    --output $symbolArchive @requireSymbolArgs 2>&1
$code = $LASTEXITCODE
$ErrorActionPreference = $previous
$out | ForEach-Object { Write-Host "stage: symbols: $_" }
if ($code -ne 0 -or -not (Test-Path -LiteralPath $symbolArchive -PathType Leaf)) { Fail "the symbol archive failed ($code)" }
$files = @(Get-ChildItem -LiteralPath $Destination -Recurse -File)
$bytes = ($files | Measure-Object -Property Length -Sum).Sum
Write-Host ("stage: ok {0} ({1} files, {2:N1} MB); symbols {3}" -f $Destination, $files.Count, ($bytes / 1MB), $symbolArchive)
exit 0
