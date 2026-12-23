# For an already isolated Windows VM. Never modifies adapters or running processes.
$ErrorActionPreference = 'Stop'
$active = [System.Net.NetworkInformation.NetworkInterface]::GetAllNetworkInterfaces() |
    Where-Object { $_.OperationalStatus -eq 'Up' -and $_.NetworkInterfaceType -ne 'Loopback' }
if ($active) { throw 'Use a disconnected guest. An external interface is up.' }
$senders = Get-Process | Where-Object { $_.ProcessName -like 'Blendity*' }
if ($senders) { throw 'Close all Blendity processes in the guest.' }
Write-Output "No running Blendity process or active non-loopback adapter at $([datetime]::UtcNow.ToString('o'))"
