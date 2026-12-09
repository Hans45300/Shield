<#
.SYNOPSIS
    Script de configuration CMake, compilation et exécution des tests Catch2 pour Shield.
.EXAMPLE
    .\Utilities\BuildAndTest.ps1 -Config Debug -Module dsp.shapes
.EXAMPLE
    .\Utilities\BuildAndTest.ps1 -Config Release -Target All -Clean
#>

[CmdletBinding()]
param(
    [Parameter(HelpMessage = "Configuration de build CMake")]
    [ValidateSet("Debug", "Release", "RelWithDebInfo")]
    [string]$Config = "Debug",

    [Parameter(HelpMessage = "Cible à compiler")]
    [ValidateSet("ShieldTests", "Shield", "Shield_VST3", "Shield_Standalone", "All")]
    [string]$Target = "ShieldTests",

    [Parameter(HelpMessage = "Filtrer les tests par module de l'arborescence (ex: common, dsp.shapes)")]
    [ValidateSet(
        "All",
        "common",
        "platform",
        "parameters",
        "dsp",
        "dsp.core",
        "dsp.shapes",
        "dsp.oscillators",
        "dsp.filters",
        "dsp.effects",
        "dsp.voices",
        "modulation",
        "audio",
        "presets",
        "ui"
    )]
    [string]$Module = "All",

    [Parameter(HelpMessage = "Tag Catch2 personnalisé optionnel (ex: [simd] ou [random])")]
    [string]$CatchTag = "",

    [Parameter(HelpMessage = "Dossier de build CMake")]
    [string]$BuildDir = "build",

    [Parameter(HelpMessage = "Supprimer le dossier de build avant de reconfigurer")]
    [switch]$Clean,

    [Parameter(HelpMessage = "Compiler uniquement sans lancer les tests")]
    [switch]$SkipTests,

    [Parameter(HelpMessage = "Active les instructions AVX2 explicites (x86_64)")]
    [switch]$EnableAVX2
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

# Résolution de la racine du dépôt (parent de Utilities/)
$RepoRoot = Resolve-Path (Join-Path $PSScriptRoot "..")
$FullBuildDir = Join-Path $RepoRoot $BuildDir

Push-Location $RepoRoot
try {
    # 1. Nettoyage optionnel
    if ($Clean -and (Test-Path $FullBuildDir)) {
        Write-Host ">>> Nettoyage du dossier de build : $FullBuildDir" -ForegroundColor Yellow
        Remove-Item -Path $FullBuildDir -Recurse -Force
    }

    # 2. Configuration CMake
    $AvxFlag = if ($EnableAVX2) { "ON" } else { "OFF" }
    $CopyPluginFlag = if ($Target -eq "ShieldTests") { "OFF" } else { "ON" }

    Write-Host ">>> Configuration CMake ($Config)..." -ForegroundColor Cyan
    cmake -S $RepoRoot -B $FullBuildDir `
        -DCMAKE_BUILD_TYPE=$Config `
        -DSHIELD_BUILD_TESTS=ON `
        -DSHIELD_ENABLE_AVX2=$AvxFlag `
        -DSHIELD_COPY_PLUGIN=$CopyPluginFlag

    if ($LASTEXITCODE -ne 0) {
        throw "Échec de la configuration CMake."
    }

    # 3. Compilation (parallélisée sur tous les cœurs CPU)
    $CpuCount = [Environment]::ProcessorCount
    $BuildArgs = @("--build", $FullBuildDir, "--config", $Config, "--parallel", $CpuCount)
    if ($Target -ne "All") {
        $BuildArgs += @("--target", $Target)
    }

    Write-Host ">>> Compilation de '$Target' ($Config) sur $CpuCount cœurs..." -ForegroundColor Cyan
    & cmake @BuildArgs

    if ($LASTEXITCODE -ne 0) {
        throw "Échec de la compilation."
    }

    # 4. Exécution des tests Catch2
    if (-not $SkipTests -and ($Target -eq "ShieldTests" -or $Target -eq "All")) {
        Write-Host ">>> Exécution des tests unitaires..." -ForegroundColor Green

        # Localisation de l'exécutable ShieldTests (multi-config MSVC vs single-config Ninja/Make)
        $ExeName = if ($IsWindows -or $env:OS -eq "Windows_NT") { "ShieldTests.exe" } else { "ShieldTests" }
        $MultiConfigExe = Join-Path $FullBuildDir "$Config\$ExeName"
        $SingleConfigExe = Join-Path $FullBuildDir $ExeName

        $TestExe = if (Test-Path $MultiConfigExe) { $MultiConfigExe }
                   elseif (Test-Path $SingleConfigExe) { $SingleConfigExe }
                   else { $null }

        if ($null -ne $TestExe) {
            # Construction du filtre de tags Catch2 à partir de -Module et -CatchTag
            $FilterParts = @()
            if ($Module -ne "All") {
                # Convertit "dsp.shapes" en "[dsp][shapes]"
                $ModuleTags = ($Module -split "\.") | ForEach-Object { "[$_]" }
                $FilterParts += ($ModuleTags -join "")
            }
            if (-not [string]::IsNullOrWhiteSpace($CatchTag)) {
                $FilterParts += $CatchTag
            }

            $CatchArgs = @("--reporter", "console", "--durations", "yes")
            if ($FilterParts.Count -gt 0) {
                $CombinedFilter = $FilterParts -join ""
                Write-Host "    Filtre Catch2 actif : $CombinedFilter" -ForegroundColor DarkGray
                $CatchArgs += $CombinedFilter
            }

            & $TestExe @CatchArgs
            if ($LASTEXITCODE -ne 0) {
                throw "Certains tests unitaires ont échoué."
            }
        }
        else {
            # Fallback CTest si le chemin de l'exécutable est personnalisé
            ctest --test-dir $FullBuildDir -C $Config --output-on-failure
            if ($LASTEXITCODE -ne 0) {
                throw "Échec de CTest."
            }
        }

        Write-Host ">>> Tous les tests sont passés avec succès !" -ForegroundColor Green
    }
}
finally {
    Pop-Location
}
