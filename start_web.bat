@echo off
echo 🚀 Order Book Engine Web Dashboard
echo 🌐 Starting HTTP server on port 8080...
echo.

cd /d "%~dp0"

REM Check if web directory exists
if not exist "web\index.html" (
    echo ❌ Error: Web directory not found or index.html missing
    echo 💡 Please ensure the 'web' directory exists with index.html and script.js
    pause
    exit /b 1
)

echo 📁 Web directory found: %CD%\web
echo 🔗 Opening browser to http://localhost:8080
echo.

REM Start PowerShell HTTP server
powershell -Command "& { $listener = New-Object System.Net.HttpListener; $listener.Prefixes.Add('http://localhost:8080/'); $listener.Start(); Write-Host '🚀 HTTP Server started on port 8080'; Write-Host '🌐 Open your browser to: http://localhost:8080'; Write-Host '🔄 Press Ctrl+C to stop the server'; Write-Host ''; while ($listener.IsListening) { $context = $listener.GetContext(); $request = $context.Request; $response = $context.Response; $localPath = $request.Url.LocalPath; $filePath = Join-Path 'web' $localPath.TrimStart('/'); if ($localPath -eq '/' -or $localPath -eq '') { $filePath = 'web\index.html'; } if (Test-Path $filePath -and (Get-Item $filePath) -is [System.IO.FileInfo]) { $content = [System.IO.File]::ReadAllBytes($filePath); $response.ContentLength64 = $content.Length; $response.OutputStream.Write($content, 0, $content.Length); Write-Host \"Served: $localPath -> $filePath\"; } else { $response.StatusCode = 404; $notFound = [System.Text.Encoding]::UTF8.GetBytes('404 - File not found'); $response.ContentLength64 = $notFound.Length; $response.OutputStream.Write($notFound, 0, $notFound.Length); Write-Host \"404: $localPath\"; } $response.Close(); } }"

pause
