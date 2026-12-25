#Requires -RunAsAdministrator
param([ValidateSet("Install","Remove")] [string] $Action = "Install")
$ErrorActionPreference = 'Stop'
if (-not [Environment]::Is64BitProcess) { throw "Use 64-bit PowerShell." }
$folder = Join-Path $env:ProgramFiles "VeylumaCam"
$target = Join-Path $folder "VeylumaCamera.dll"
if ($Action -eq "Install") {
    New-Item -ItemType Directory -Force -Path $folder | Out-Null
    Copy-Item (Join-Path $PSScriptRoot "VeylumaCamera.dll") $target -Force
    $argsList = @('/s', ('"' + $target + '"'))
} else {
    $argsList = @('/s','/u',('"' + $target + '"'))
}
$p = Start-Process "$env:SystemRoot\System32\regsvr32.exe" -ArgumentList $argsList -Wait -PassThru
if ($p.ExitCode -ne 0) { throw "Camera registration failed with code $($p.ExitCode)." }
if ($Action -eq "Remove") { Remove-Item -LiteralPath $target }
Write-Host "VeylumaCam camera setup complete ($Action)."
