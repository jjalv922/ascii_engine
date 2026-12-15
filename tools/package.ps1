# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 jjalv922 - ASCII Engine
#requires -Version 7
<#
.SYNOPSIS
Builds the Windows x64 release packages (static and dynamic library) of a tagged version.
.EXAMPLE
.\tools\package.ps1 -Tag v0.1.2
#>
param(
    [Parameter(Mandatory)][string]$Tag,
    [string]$OutDir = 'dist'
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true

$root = Split-Path $PSScriptRoot -Parent
$out = New-Item -ItemType Directory -Force ([IO.Path]::GetFullPath($OutDir, (Get-Location).Path))
$work = Join-Path ([IO.Path]::GetTempPath()) "ae-package-$Tag-$PID"
$src = Join-Path $work 'src'
$version = $Tag.TrimStart('v')

git -C $root worktree add --detach $src "refs/tags/$Tag" | Out-Null
try {
    # versions up to 0.1.1 force a static library: drop the keyword so BUILD_SHARED_LIBS applies
    $cmakeLists = Join-Path $src 'CMakeLists.txt'
    (Get-Content $cmakeLists -Raw) -replace 'add_library\(ascii_engine STATIC ', 'add_library(ascii_engine ' |
        Set-Content $cmakeLists -NoNewline

    foreach ($kind in 'static', 'dynamic') {
        $build = Join-Path $work "build-$kind"
        $shared = if ($kind -eq 'dynamic') { 'ON' } else { 'OFF' }
        cmake -S $src -B $build -A x64 "-DBUILD_SHARED_LIBS=$shared" -DCMAKE_WINDOWS_EXPORT_ALL_SYMBOLS=ON `
            -DAE_BUILD_EXAMPLES=OFF -DAE_BUILD_GAME=OFF -DAE_BUILD_TESTS=OFF | Out-Host
        cmake --build $build --config Release | Out-Host

        $name = "ascii_engine-$version-windows-x64-$kind"
        $pkg = Join-Path $work $name
        New-Item -ItemType Directory -Force "$pkg/lib", "$pkg/include" | Out-Null
        Copy-Item "$src/include/ae" "$pkg/include" -Recurse
        Copy-Item "$build/Release/ascii_engine.lib" "$pkg/lib"
        if ($kind -eq 'dynamic') {
            New-Item -ItemType Directory -Force "$pkg/bin" | Out-Null
            Copy-Item "$build/Release/ascii_engine.dll" "$pkg/bin"
        }
        Copy-Item "$src/LICENSE", "$src/NOTICE", "$src/README.md" $pkg
        $usage = if ($kind -eq 'static') {
            'Static library: link lib/ascii_engine.lib together with user32.lib, gdi32.lib and winmm.lib.'
        } else {
            'Dynamic library: link the import library lib/ascii_engine.lib and ship bin/ascii_engine.dll next to your program.'
        }
        Set-Content "$pkg/USAGE.txt" @(
            "ASCII Engine $version - Windows x64, MSVC Release, dynamic C runtime (/MD).",
            'Add include/ to your include path. Requires the Microsoft Visual C++ Redistributable (x64) on the target machine.',
            $usage)
        Compress-Archive -Path $pkg -DestinationPath (Join-Path $out "$name.zip") -Force
    }
}
finally {
    git -C $root worktree remove --force $src
    Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue
}
