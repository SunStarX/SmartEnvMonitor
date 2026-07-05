#!/usr/bin/env pwsh
# Automate IntelliSense reset, window reload, and open jump-test files in Cursor.

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$Workspace = Join-Path $Root "SmartEnvMonitor.code-workspace"
$MainFile = Join-Path $Root "User\app\main.c"
$DhtFile = Join-Path $Root "User\dht11\bsp_dht11.c"

function Invoke-CursorUrl([string]$Url) {
    $cursor = (Get-Command cursor -ErrorAction SilentlyContinue).Source
    if (-not $cursor) { $cursor = (Get-Command cursor.cmd -ErrorAction SilentlyContinue).Source }
    if (-not $cursor) { throw "cursor CLI not found" }
    & $cursor --open-url $Url | Out-Null
}

Write-Host "==> Regenerating compile_commands.json ..."
py -3 (Join-Path $Root "Tools\generate_compile_commands.py") | Out-Null

Write-Host "==> Clearing local IntelliSense cache folders ..."
@(
    (Join-Path $Root ".vscode\ipch"),
    (Join-Path $Root ".vscode\.browse.VC.db"),
    (Join-Path $Root ".vscode\.BROWSE.VC.DB")
) | ForEach-Object {
    if (Test-Path $_) {
        Remove-Item $_ -Recurse -Force -ErrorAction SilentlyContinue
        Write-Host "    removed $_"
    }
}

Write-Host "==> Opening workspace ..."
cursor -r $Workspace | Out-Null
Start-Sleep -Seconds 3

Write-Host "==> Reset IntelliSense Database (C_Cpp.ResetDatabase) ..."
Invoke-CursorUrl "vscode://vscode.executeCommand/C_Cpp.ResetDatabase"
Start-Sleep -Seconds 2

Write-Host "==> Reload Window ..."
Invoke-CursorUrl "vscode://vscode.executeCommand/workbench.action.reloadWindow"
Start-Sleep -Seconds 8

Write-Host "==> Open main.c at DHT11_Init call site ..."
cursor -r -g "${MainFile}:284" $Workspace | Out-Null
Start-Sleep -Seconds 2

Write-Host "==> Open DHT11_Init definition (expected F12 target) ..."
cursor -r -g "${DhtFile}:9" $Workspace | Out-Null

Write-Host ""
Write-Host "Done. main.c:284 and bsp_dht11.c:9 are opened."
Write-Host "Wait for Parsing/Indexing in status bar, then press F12 on DHT11_Init to confirm."
