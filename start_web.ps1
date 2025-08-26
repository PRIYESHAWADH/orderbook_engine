# Order Book Engine Web Dashboard HTTP Server
# Run this script to start the web server on port 8080

Write-Host "🚀 Order Book Engine Web Dashboard" -ForegroundColor Cyan
Write-Host "🌐 Starting HTTP server on port 8080..." -ForegroundColor Yellow
Write-Host ""

# Check if web directory exists
$webDir = Join-Path $PSScriptRoot "web"
if (-not (Test-Path (Join-Path $webDir "index.html"))) {
    Write-Host "❌ Error: Web directory not found or index.html missing" -ForegroundColor Red
    Write-Host "💡 Please ensure the 'web' directory exists with index.html and script.js" -ForegroundColor Yellow
    Read-Host "Press Enter to exit"
    exit 1
}

Write-Host "📁 Web directory found: $webDir" -ForegroundColor Green
Write-Host "🔗 Opening browser to http://localhost:8080" -ForegroundColor Green
Write-Host ""

# Start HTTP server
try {
    $listener = New-Object System.Net.HttpListener
    $listener.Prefixes.Add("http://localhost:8080/")
    $listener.Start()
    
    Write-Host "🚀 HTTP Server started successfully on port 8080" -ForegroundColor Green
    Write-Host "🌐 Open your browser to: http://localhost:8080" -ForegroundColor Cyan
    Write-Host "🔄 Press Ctrl+C to stop the server" -ForegroundColor Yellow
    Write-Host ""
    
    # Open browser
    Start-Process "http://localhost:8080"
    
    # Server loop
    while ($listener.IsListening) {
        $context = $listener.GetContext()
        $request = $context.Request
        $response = $context.Response
        
        $localPath = $request.Url.LocalPath
        $filePath = Join-Path $webDir $localPath.TrimStart('/')
        
        # Default to index.html for root path
        if ($localPath -eq '/' -or $localPath -eq '') {
            $filePath = Join-Path $webDir "index.html"
        }
        
        if (Test-Path $filePath -and (Get-Item $filePath) -is [System.IO.FileInfo]) {
            # Serve file
            $content = [System.IO.File]::ReadAllBytes($filePath)
            $response.ContentLength64 = $content.Length
            
            # Set content type based on file extension
            $extension = [System.IO.Path]::GetExtension($filePath)
            switch ($extension) {
                ".html" { $response.ContentType = "text/html" }
                ".js" { $response.ContentType = "application/javascript" }
                ".css" { $response.ContentType = "text/css" }
                default { $response.ContentType = "application/octet-stream" }
            }
            
            $response.OutputStream.Write($content, 0, $content.Length)
            Write-Host "✅ Served: $localPath -> $filePath" -ForegroundColor Green
        } else {
            # 404 Not Found
            $response.StatusCode = 404
            $notFound = [System.Text.Encoding]::UTF8.GetBytes("404 - File not found: $localPath")
            $response.ContentLength64 = $notFound.Length
            $response.OutputStream.Write($notFound, 0, $notFound.Length)
            Write-Host "❌ 404: $localPath" -ForegroundColor Red
        }
        
        $response.Close()
    }
    
} catch {
    Write-Host "❌ Server error: $($_.Exception.Message)" -ForegroundColor Red
    if ($_.Exception.InnerException) {
        Write-Host "   Inner error: $($_.Exception.InnerException.Message)" -ForegroundColor Red
    }
} finally {
    if ($listener) {
        $listener.Stop()
        Write-Host "🛑 Server stopped" -ForegroundColor Yellow
    }
}

Read-Host "Press Enter to exit"
