# Runs a script in the portable MSYS2 environment: msys.ps1 <script> [arguments]
$env:MSYSTEM = 'CLANG64'
$env:CHERE_INVOKING = '1'
$script = (Resolve-Path $args[0]).Path -replace '\\', '/'
$rest = @($args | Select-Object -Skip 1)
& "$PSScriptRoot\..\..\_toolchain\msys64\usr\bin\bash.exe" -l $script @rest
exit $LASTEXITCODE
