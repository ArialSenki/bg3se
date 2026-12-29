param(
    [ValidateSet('Release', 'Devel', 'Nightly')]
    [string] $Channel = 'Release',
    [ValidatePattern('^v[0-9]+$')]
    [string] $PlatformToolset
)
$ErrorActionPreference = 'Stop'

# Local build only. A developer's usual post-build copy must never run here.
$BuildFlags = @(
    '/t:Rebuild', '/nologo', '/m:1', '/p:Platform=x64', '/p:CL_MPCount=1',
    "/p:SolutionDir=$PSScriptRoot/", '/p:BuildProjectReferences=false',
    '/p:PostBuildEventUseInBuild=false', '/p:BG3_BIN_DIR='
)
if ($PlatformToolset) {
    $BuildFlags += "/p:PlatformToolset=$PlatformToolset"
}

function Invoke-ProjectBuild([string] $Project, [string] $Configuration = 'Release') {
    & msbuild.exe "$Project\$Project.vcxproj" "/p:Configuration=$Configuration" @BuildFlags
    if ($LASTEXITCODE -ne 0) {
        throw "$Project build failed with exit code $LASTEXITCODE"
    }
}

$Channel = @('Release', 'Devel', 'Nightly') -eq $Channel | Select-Object -First 1
$BuildInfo = Join-Path $PSScriptRoot 'BG3Extender\Extender\BuildInfo.h'
$Config = Join-Path $PSScriptRoot 'CoreLib\Config.h'
$BinDir = $env:BG3_BIN_DIR

Push-Location -LiteralPath $PSScriptRoot
try {
    $env:BG3_BIN_DIR = $null
    if ($Channel -ne 'Release') {
        $OldInfo = [IO.File]::ReadAllBytes($BuildInfo)
        $OldConfig = [IO.File]::ReadAllBytes($Config)
    }
    try {
        # The checked-in headers already select Release.
        if ($Channel -ne 'Release') {
            Set-Content -LiteralPath $BuildInfo -Encoding Ascii -Value @(
                '#define SE_IS_DEVELOPER_BUILD',
                ('#define SE_BUILD_CHANNEL "{0}"' -f $Channel),
                '#undef SE_CERTIFICATION_ID'
            )
            Set-Content -LiteralPath $Config -Encoding Ascii -Value '#define SE_RELEASE_ASSERTS'
        }

        # The solution omits Optick. Keep this order in sync with BUILDING.md.
        foreach ($Project in 'CoreLib', 'BG3Updater', 'ResourceBundler', 'LuaLib', 'imgui', 'Optick') {
            Invoke-ProjectBuild $Project
        }
        Invoke-ProjectBuild BG3Extender 'Game Release'
    }
    finally {
        if ($Channel -ne 'Release') {
            [IO.File]::WriteAllBytes($BuildInfo, $OldInfo)
            [IO.File]::WriteAllBytes($Config, $OldConfig)
        }
    }

    $OutDir = Join-Path $PSScriptRoot ('publish\' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
    & python -I -B package-release.py --channel $Channel --symbols --output $OutDir
    if ($LASTEXITCODE -ne 0) {
        throw "Packaging failed with exit code $LASTEXITCODE"
    }
    Write-Output "Local packages written to $OutDir"
}
finally {
    $env:BG3_BIN_DIR = $BinDir
    Pop-Location
}
