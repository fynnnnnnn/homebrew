# Sends ytmusic.elf to the ELF loader of the PS5: send.ps1 <PS5-IP> [port, default 9021]
param([Parameter(Mandatory)][string]$Ip, [int]$Port = 9021)
$ErrorActionPreference = 'Stop'
$elf = [IO.File]::ReadAllBytes((Join-Path $PSScriptRoot '..\ytmusic.elf'))
$client = New-Object Net.Sockets.TcpClient
if (-not $client.ConnectAsync($Ip, $Port).Wait(5000)) { throw "No connection to ${Ip}:$Port. Is the ELF loader running?" }
$stream = $client.GetStream()
$stream.Write($elf, 0, $elf.Length)
$stream.Flush()
$client.Client.Shutdown('Send')
Start-Sleep -Milliseconds 500
$client.Close()
"Sent $($elf.Length) bytes to ${Ip}:$Port. Now open http://${Ip}:9301"
