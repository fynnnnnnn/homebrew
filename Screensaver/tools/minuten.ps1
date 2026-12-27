# Changes the time until the screensaver comes: minuten.ps1 <PS5-IP> <minutes, 0 = off> [port, default 9021]
param([Parameter(Mandatory)][string]$Ip, [Parameter(Mandatory)][ValidateRange(0, 1440)][double]$Minuten, [int]$Port = 9021)
$ErrorActionPreference = 'Stop'
$elf = [IO.File]::ReadAllBytes((Join-Path $PSScriptRoot '..\build\minuten.elf'))
$latin = [Text.Encoding]::GetEncoding(28591)
$at = $latin.GetString($elf).IndexOf('MINUTEN=0000000000')
if ($at -lt 0) { throw 'build\minuten.elf is not usable' }
$number = $Minuten.ToString('0000000.00', [Globalization.CultureInfo]::InvariantCulture)
[Array]::Copy($latin.GetBytes($number), 0, $elf, $at + 8, 10)
$client = New-Object Net.Sockets.TcpClient
if (-not $client.ConnectAsync($Ip, $Port).Wait(5000)) { throw "No connection to ${Ip}:$Port. Is the ELF loader running?" }
$stream = $client.GetStream()
$stream.Write($elf, 0, $elf.Length)
$client.Client.Shutdown('Send')
(New-Object IO.StreamReader($stream, [Text.Encoding]::UTF8)).ReadToEnd()
$client.Close()
