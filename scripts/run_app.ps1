param(
    [int]$Port = 8765,
    [string]$AppDir = "C:\Users\김민석(MinSeokKim)\HHKB-YDKB-Custom\app"
)

$url = "http://localhost:$Port/"
Write-Host "==> Starting HHKB-YDKB-Custom Configurator at $url" -ForegroundColor Cyan
Write-Host "    (Chrome / Edge required for WebHID support. Press Ctrl+C to stop.)" -ForegroundColor Gray

# Wait until localhost:$Port is actually listening before opening the browser
Start-Job -ScriptBlock {
    param($p, $u)
    for ($i = 0; $i -lt 30; $i++) {
        try {
            $c = New-Object System.Net.Sockets.TcpClient
            $c.Connect("127.0.0.1", $p)
            $c.Close()
            Start-Process $u
            break
        } catch {
            Start-Sleep -Milliseconds 300
        }
    }
} -ArgumentList $Port, $url | Out-Null

$env:MSYSTEM = "MINGW64"
$msysBash = "C:\QMK_MSYS\usr\bin\bash.exe"

# Use Python HTTP server on localhost (WebHID requires localhost or https)
$p = $AppDir -replace '\\', '/'
$p = [regex]::Replace($p, '^([A-Za-z]):', { param($m) '/' + $m.Groups[1].Value.ToLower() })
& $msysBash -lc "export PATH=/mingw64/bin:/usr/bin:`$PATH; cd '$p' && python3 -m http.server $Port"
