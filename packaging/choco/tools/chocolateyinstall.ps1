$ErrorActionPreference = 'Stop'
$tools = Split-Path -Parent $MyInvocation.MyCommand.Definition
Install-ChocolateyZipPackage -PackageName 'kollapse' -UnzipLocation $tools `
  -Url64bit 'https://github.com/BaxterWolf/Kollapse/releases/download/v1.2.1/Kollapse-Windows.zip' `
  -Checksum64 'b747c8cb6dc62504a2bde656f61c5b90e1283c0ebbd77161c07e44c27f7eac3f' -ChecksumType64 'sha256'
New-Item "$tools\Kollapse\kollapsew.exe.gui" -ItemType File -Force | Out-Null   # window app: the shim doesn't wait for it
