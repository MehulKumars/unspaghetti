<#
Builds the plugin for one or more engine versions and packs what a user needs into zip files.

    powershell -ExecutionPolicy Bypass -File Scripts\Package.ps1 -Engine 5.5,5.9

It packs the last commit, not your working folder, so that a download can always be traced back to one. The zips land in Package\.
Compiling happens in a folder that says nothing about you, because the compiler writes the path of every source file into the DLL.
#>
param(
	[string[]]$Engine = @("5.5", "5.9"),
	[string]$Out = (Join-Path $PSScriptRoot "..\Package"),
	[string]$Work = (Join-Path $env:PUBLIC "UnspaghettiBuild")
)
$ErrorActionPreference = "Stop"
$Repo = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$Engine = $Engine | ForEach-Object { $_ -split "," }      # -File hands over "5.5,5.9" as one text
$Commit = (git -C $Repo rev-parse --short HEAD)
$Version = (Get-Content (Join-Path $Repo "Unspaghetti.uplugin") -Raw | ConvertFrom-Json).VersionName
New-Item -ItemType Directory -Force $Out, $Work | Out-Null; $Out = (Resolve-Path $Out).Path

function Find-Engine([string]$V) {
	$Key = "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$V"
	if (Test-Path $Key) { $Dir = (Get-ItemProperty $Key).InstalledDirectory; if ($Dir -and (Test-Path $Dir)) { return $Dir } }
	$Dir = "C:\Program Files\Epic Games\UE_$V"; if (Test-Path $Dir) { return $Dir }
	throw "Unreal Engine $V was not found."
}

foreach ($V in $Engine) {
	$Uat = Join-Path (Find-Engine $V) "Engine\Build\BatchFiles\RunUAT.bat"
	$Stamp = "$V-$Commit-" + (Get-Date -Format "HHmmss"); $Source = Join-Path $Work "source-$Stamp"; $Built = Join-Path $Work "built-$Stamp"; $Pack = Join-Path $Work "pack-$Stamp"; $Log = Join-Path $Work "log-$Stamp.txt"
	New-Item -ItemType Directory -Force $Source, $Pack | Out-Null
	git -C $Repo archive --format=zip -o "$Source.zip" HEAD Unspaghetti.uplugin Source Resources LICENSE
	Expand-Archive "$Source.zip" $Source

	Write-Host "UE $V : compiling, about three minutes. Log: $Log"
	$Command = Join-Path $Work "build-$Stamp.cmd"; Set-Content $Command "@call `"$Uat`" BuildPlugin -Rocket -Plugin=`"$Source\Unspaghetti.uplugin`" -Package=`"$Built`" -TargetPlatforms=Win64 > `"$Log`" 2>&1" -Encoding ASCII
	& $env:ComSpec /c $Command
	if ($LASTEXITCODE -ne 0 -or -not (Select-String -Path $Log -Pattern "BUILD SUCCESSFUL" -Quiet)) { Get-Content $Log | Select-String "error" | Select-Object -First 20; throw "UE $V : the build failed." }

	# Everything except the debug files, which are sixty times as large as the plugin.
	$Plugin = Join-Path $Pack "Unspaghetti"; Copy-Item $Built $Plugin -Recurse; Copy-Item (Join-Path $Source "LICENSE") $Plugin
	Get-ChildItem $Plugin -Recurse -Filter *.pdb | Remove-Item
	foreach ($File in Get-ChildItem $Plugin -Recurse -File) {
		$Text = [Text.Encoding]::GetEncoding(28591).GetString([IO.File]::ReadAllBytes($File.FullName))
		if ($Text.IndexOf($env:USERPROFILE, [StringComparison]::OrdinalIgnoreCase) -ge 0) { throw "$($File.Name) contains the path of your user folder." }
	}
	$Zip = Join-Path $Out "Unspaghetti-$Version-UE$V-Win64.zip"
	# Not Compress-Archive: in Windows PowerShell it writes backslashes into the zip, which other systems do not read as folders.
	if (Test-Path $Zip) { Remove-Item $Zip }; & "$env:SystemRoot\System32\tar.exe" -a -c -f $Zip -C $Pack Unspaghetti; if ($LASTEXITCODE -ne 0) { throw "UE $V : packing failed." }
	"{0}  {1:N0} KB  commit {2}  SHA256 {3}" -f (Split-Path $Zip -Leaf), ((Get-Item $Zip).Length / 1KB), $Commit, (Get-FileHash $Zip).Hash
}
