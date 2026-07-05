#!/usr/bin/env pwsh
# One-click IntelliSense setup for SmartEnvMonitor in Cursor.

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$Workspace = Join-Path $Root "SmartEnvMonitor.code-workspace"

Write-Host "==> Regenerating compile_commands.json ..."
py -3 (Join-Path $Root "Tools\generate_compile_commands.py")
if ($LASTEXITCODE -ne 0) { throw "Failed to generate compile_commands.json" }

Write-Host "==> Disabling conflicting clangd extension for this launch ..."
$cursorCmd = Get-Command cursor -ErrorAction SilentlyContinue
if (-not $cursorCmd) {
    $cursorCmd = Get-Command cursor.cmd -ErrorAction SilentlyContinue
}
if ($cursorCmd) {
    & $cursorCmd.Source --disable-extension llvm-vs-code-extensions.vscode-clangd $Workspace
    Write-Host "==> Opened workspace in Cursor (clangd disabled)."
} else {
    Write-Host "WARN: cursor CLI not found. Please open $Workspace manually."
}

Write-Host ""
Write-Host "Done. In Cursor run:"
Write-Host "  Ctrl+Shift+P -> C/C++: Reset IntelliSense Database"
Write-Host "  Ctrl+Shift+P -> Developer: Reload Window"
Write-Host "Then F12 on DHT11_Init in main.c to test."
