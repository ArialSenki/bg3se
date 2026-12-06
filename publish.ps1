param($Channel = "Release")
$ErrorActionPreference = "Stop"

# Local build and packaging. Upstream's version of this script signed the package,
# updated the update server's manifests and uploaded everything to S3; this fork has
# no update server, so it only builds and leaves the files in publish\<date>.

if ($Channel -ne "Devel" -And $Channel -ne "Release" -And $Channel -ne "Nightly") {
	Write-Error -Message "Usage: publish.ps1 [Devel|Release|Nightly]"
	Exit 1
}

$RootPath = (Get-Location).Path
$OutDir = Join-Path $RootPath ("publish\" + (Get-Date -Format "yyyyMMdd-HHmm"))

function Build-Extender
{
	# Force a build date refresh
	(gci BG3Extender/Extender/Shared/Console.cpp).LastWriteTime = Get-Date

	if ($Channel -eq "Release") {
		$BuildInfo = "#undef SE_IS_DEVELOPER_BUILD`r`n"
	} else {
		$BuildInfo = "#define SE_IS_DEVELOPER_BUILD`r`n"
	}

	$BuildInfo += "#define SE_BUILD_CHANNEL `"$Channel`"`r`n"
	$BuildInfo += "#undef SE_CERTIFICATION_ID`r`n"

	echo $BuildInfo | Out-File -FilePath BG3Extender/Extender/BuildInfo.h
	(gci BG3Extender/Extender/BuildInfo.h).LastWriteTime = Get-Date

	if ($Channel -eq "Release") {
		$CLConfig = "#undef SE_RELEASE_ASSERTS`r`n"
	} else {
		$CLConfig = "#define SE_RELEASE_ASSERTS`r`n"
	}

	echo $CLConfig | Out-File -FilePath CoreLib/Config.h
	(gci CoreLib/Config.h).LastWriteTime = Get-Date

	Write-Output " ===== BUILDING GAME EXTENDER ===== "
	msbuild BG3Tools.sln "/p:Configuration=Game Release" /t:Build /m /nologo /verbosity:quiet /consoleloggerparameters:summary
	if ($LASTEXITCODE -ne 0) {
		Write-Error "Build failed: $LASTEXITCODE"
	}

	Write-Output " ===== BUILDING LOADER ===== "
	msbuild BG3Updater/BG3Updater.vcxproj /p:Configuration=Release /p:Platform=x64 /t:Build /m /nologo /verbosity:quiet /consoleloggerparameters:summary "/property:SolutionDir=$RootPath\"
	if ($LASTEXITCODE -ne 0) {
		Write-Error "Loader build failed: $LASTEXITCODE"
	}
}

function Create-Package
{
	New-Item "$OutDir\Game" -ItemType "directory" -Force | Out-Null
	New-Item "$OutDir\PDB" -ItemType "directory" -Force | Out-Null

	git show -s --format="BG3SE Version: Commit %H, %cD" > "$OutDir\Game\Version.txt"
	Copy-Item "x64\Release\BG3Updater.dll" -Destination "$OutDir\Game\DWrite.dll"
	Copy-Item "x64\Game Release\BG3ScriptExtender.dll" -Destination "$OutDir\Game\BG3ScriptExtender.dll"

	Copy-Item "x64\Release\BG3Updater.pdb" -Destination "$OutDir\PDB\BG3Updater.pdb"
	Copy-Item "x64\Game Release\BG3ScriptExtender.pdb" -Destination "$OutDir\PDB\BG3ScriptExtender.pdb"

	Compress-Archive -Path "$OutDir\Game\*" -DestinationPath "$OutDir\BG3ScriptExtender.zip" -CompressionLevel Optimal -Force
}

Build-Extender
Create-Package

Write-Output "Package written to $OutDir"
