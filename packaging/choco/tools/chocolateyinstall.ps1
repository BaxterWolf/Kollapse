$ErrorActionPreference = 'Stop'
$tools = Split-Path -Parent $MyInvocation.MyCommand.Definition
Install-ChocolateyZipPackage -PackageName 'kollapse' -UnzipLocation $tools `
  -Url64bit 'https://github.com/BaxterWolf/Kollapse/releases/download/v1.3.0/Kollapse-Windows.zip' `
  -Checksum64 '463708fda289831b787a4b04188cd96a3205168bdfd30b419da203ef3b547b0b' -ChecksumType64 'sha256'
New-Item "$tools\Kollapse\kollapsew.exe.gui" -ItemType File -Force | Out-Null   # window app: the shim doesn't wait for it
