# Sends build\screensaver.elf to the ELF loader of the PS5 and shows its log: send.ps1 <PS5-IP> [port, default 9021] [-File other.elf]
param([Parameter(Mandatory)][string]$Ip, [int]$Port = 9021, [string]$File = "screensaver.elf")
$ErrorActionPreference = 'Stop'
$elf = [IO.File]::ReadAllBytes((Join-Path $PSScriptRoot "..\build\$File"))
$client = New-Object Net.Sockets.TcpClient
if (-not $client.ConnectAsync($Ip, $Port).Wait(5000)) { throw "No connection to ${Ip}:$Port. Is the ELF loader running?" }
$stream = $client.GetStream()
$stream.Write($elf, 0, $elf.Length)
$stream.Flush()
$client.Client.Shutdown('Send')
"Sent $($elf.Length) bytes to ${Ip}:$Port. Log (Ctrl+C stops only this display):"
$reader = New-Object IO.StreamReader($stream, [Text.Encoding]::UTF8)
try { while ($null -ne ($line = $reader.ReadLine())) { $line } } catch { 'The connection ended.' }
$client.Close()
'If no log appeared here, it is on the console: /data/screensaver/log.txt'
