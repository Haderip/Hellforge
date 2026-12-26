@echo off
setlocal
set "D2GL_JSON=%~dp0d2gl.json"

if not exist "%D2GL_JSON%" (
    echo [ERROR] d2gl.json not found in:
    echo   "%~dp0"
    echo Place disable_hellforge.bat in your offline Project Diablo 2 folder next to d2gl.json and Game.exe.
    echo.
    pause
    exit /b 1
)

powershell -NoProfile -ExecutionPolicy Bypass -Command ^
    "$path = '%D2GL_JSON%';" ^
    "$raw = [System.IO.File]::ReadAllText($path);" ^
    "$json = $raw | ConvertFrom-Json;" ^
    "if ($null -ne $json.other -and ($json.other.PSObject.Properties.Name -contains 'load_dlls_late')) {" ^
    "    $target = $json.other;" ^
    "} elseif ($json.PSObject.Properties.Name -contains 'load_dlls_late') {" ^
    "    $target = $json;" ^
    "} else {" ^
    "    Write-Host '[INFO] No load_dlls_late entry found in d2gl.json. Nothing to disable.';" ^
    "    exit 0;" ^
    "}" ^
    "$current = [string]$target.load_dlls_late;" ^
    "$parts = @($current -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_ -ne '' });" ^
    "$filtered = @($parts | Where-Object { $_.ToLowerInvariant() -ne 'hellforge.dll' });" ^
    "if ($filtered.Count -eq $parts.Count) {" ^
    "    Write-Host '[INFO] Hellforge.dll was not enabled in d2gl.json.';" ^
    "} else {" ^
    "    $updated = $filtered -join ',';" ^
    "    $target.load_dlls_late = $updated;" ^
    "    $out = $json | ConvertTo-Json -Depth 10;" ^
    "    [System.IO.File]::WriteAllText($path, $out, [System.Text.UTF8Encoding]::new($false));" ^
    "    Write-Host '[OK] Disabled Hellforge.dll in d2gl.json (load_dlls_late:' $updated ').';" ^
    "}"

if errorlevel 1 (
    echo [ERROR] Failed to update d2gl.json.
)

echo.
pause
