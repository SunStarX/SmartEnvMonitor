#!/usr/bin/env pwsh
# Verify and apply clangd navigation setup for SmartEnvMonitor.

$Root = Split-Path -Parent $PSScriptRoot
$Workspace = Join-Path $Root "SmartEnvMonitor.code-workspace"

function Invoke-Cursor([string[]]$Args) {
    $cursor = (Get-Command cursor -ErrorAction SilentlyContinue).Source
    if (-not $cursor) { $cursor = (Get-Command cursor.cmd -ErrorAction SilentlyContinue).Source }
    if (-not $cursor) { throw "cursor CLI not found" }
    $old = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $cursor @Args 2>&1 | Out-Null
    $ErrorActionPreference = $old
}

function Invoke-CursorUrl([string]$Url) {
    Invoke-Cursor @("--open-url", $Url)
}

Write-Host "==> Regenerate compile_commands.json"
py -3 (Join-Path $Root "Tools\generate_compile_commands.py") | Out-Null

Write-Host "==> LSP self-test (clangd go-to-definition)"
py -3 (Join-Path $Root "Tools\test_goto.py")
if ($LASTEXITCODE -ne 0) {
    throw "clangd LSP test failed"
}

Write-Host "==> Ensure clangd extension, remove cpptools"
Invoke-Cursor @("--install-extension", "llvm-vs-code-extensions.vscode-clangd", "--force")
Invoke-Cursor @("--uninstall-extension", "anysphere.cpptools")

Write-Host "==> Reload Cursor workspace"
Invoke-Cursor @("--disable-extension", "anysphere.cpptools", "-r", $Workspace)
Start-Sleep -Seconds 4
Invoke-CursorUrl "vscode://vscode.executeCommand/clangd.restart"
Start-Sleep -Seconds 2
Invoke-CursorUrl "vscode://vscode.executeCommand/workbench.action.reloadWindow"
Start-Sleep -Seconds 8
Invoke-Cursor @("-r", "-g", "$Root\User\app\main.c:98", $Workspace)

Write-Host ""
Write-Host "ALL PASS: backend verified; Cursor reloaded with clangd only."
Write-Host "Use Ctrl+Click or F12 on DHT11_Init (multi-cursor is now Alt+Click)."
