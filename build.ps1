$ErrorActionPreference = 'Stop'
[Console]::InputEncoding = [Text.UTF8Encoding]::new($false)
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
$OutputEncoding = [Console]::OutputEncoding
Set-Location -LiteralPath $PSScriptRoot
$taskLogDir = Join-Path $PSScriptRoot 'build/logs'
New-Item -ItemType Directory -Force -Path $taskLogDir | Out-Null
$taskBuildLog = Join-Path $taskLogDir ('build-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + '.log')
('Build started: ' + (Get-Date -Format o)) | Set-Content -LiteralPath $taskBuildLog -Encoding UTF8
Write-Host ('Build log: ' + $taskBuildLog)
& $env:ComSpec /d /c 'call build-steps.cmd 2>&1' | ForEach-Object {
    $taskLine = [string]$_
    Write-Host $taskLine
    Add-Content -LiteralPath $taskBuildLog -Value $taskLine -Encoding UTF8
}
$taskExit = $LASTEXITCODE
('Build finished: ' + (Get-Date -Format o) + '; exit=' + $taskExit) | Add-Content -LiteralPath $taskBuildLog -Encoding UTF8
Write-Host ('Build log: ' + $taskBuildLog)
exit $taskExit
