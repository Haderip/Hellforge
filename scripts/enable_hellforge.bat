@echo off
setlocal
set "D2GL_JSON=%~dp0d2gl.json"

if not exist "%D2GL_JSON%" (
    echo [ERROR] d2gl.json not found in:
    echo   "%~dp0"
    echo Place enable_hellforge.bat in your offline Project Diablo 2 folder next to d2gl.json and Game.exe.
    echo.
    pause
    exit /b 1
)

if not exist "%D2GL_JSON%.bak" (
    copy /y "%D2GL_JSON%" "%D2GL_JSON%.bak" >nul
    echo [INFO] Created backup: d2gl.json.bak
)

powershell -NoProfile -ExecutionPolicy Bypass -Command ^
    "$path = '%D2GL_JSON%';" ^
    "$raw = [System.IO.File]::ReadAllText($path);" ^
    "$json = $raw | ConvertFrom-Json;" ^
    "if ($null -ne $json.other -and ($json.other.PSObject.Properties.Name -contains 'load_dlls_late')) {" ^
    "    $target = $json.other;" ^
    "} elseif ($json.PSObject.Properties.Name -contains 'load_dlls_late') {" ^
    "    $target = $json;" ^
    "} elseif ($null -ne $json.other) {" ^
    "    $json.other | Add-Member -NotePropertyName 'load_dlls_late' -NotePropertyValue '' -Force;" ^
    "    $target = $json.other;" ^
    "} else {" ^
    "    $json | Add-Member -NotePropertyName 'load_dlls_late' -NotePropertyValue '' -Force;" ^
    "    $target = $json;" ^
    "}" ^
    "$current = [string]$target.load_dlls_late;" ^
    "$parts = @($current -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_ -ne '' });" ^
    "$exists = $parts | Where-Object { $_.ToLowerInvariant() -eq 'hellforge.dll' };" ^
    "if ($exists) {" ^
    "    Write-Host '[INFO] Hellforge.dll is already enabled in d2gl.json (load_dlls_late:' $current ').';" ^
    "} else {" ^
    "    $parts += 'Hellforge.dll';" ^
    "    $updated = $parts -join ',';" ^
    "    $target.load_dlls_late = $updated;" ^
    "    $out = $json | ConvertTo-Json -Depth 10;" ^
    "    [System.IO.File]::WriteAllText($path, $out, [System.Text.UTF8Encoding]::new($false));" ^
    "    Write-Host '[OK] Enabled Hellforge.dll in d2gl.json (load_dlls_late:' $updated ').';" ^
    "}"

if errorlevel 1 (
    echo [ERROR] Failed to update d2gl.json. Your backup is at d2gl.json.bak.
) else (
    echo.
    echo [REMINDER] Only launch your OFFLINE single-player copy with Hellforge enabled!
)

echo.
pause
