param(
    [Parameter(Mandatory = $true)][int]$ProcessId,
    [Parameter(Mandatory = $true)][string]$Out,
    [string]$Prefix = 'window',
    [int]$Seconds = 200,
    [double]$Every = 1.0
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class BSGrab {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr hWnd, out RECT rect);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr hWnd, IntPtr hdc, uint flags);
    [DllImport("user32.dll")] public static extern bool IsWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool IsHungAppWindow(IntPtr hWnd);
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr hWnd, ref POINT point);
}
'@
New-Item -ItemType Directory -Force $Out | Out-Null
$jpeg = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq 'image/jpeg' }
$quality = New-Object System.Drawing.Imaging.EncoderParameters 1
$quality.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter ([System.Drawing.Imaging.Encoder]::Quality), 82L

$root = Get-Process -Id $ProcessId -ErrorAction SilentlyContinue
if (-not $root) { "grab: no process $ProcessId"; exit 1 }
$born = $root.StartTime
"grab: watching process $ProcessId ($($root.ProcessName)), started $($born.ToUniversalTime().ToString('HH:mm:ss.fff')) UTC"

function Find-Window {
    $ids = @($ProcessId) + @(Get-CimInstance Win32_Process -Filter "ParentProcessId=$ProcessId" -ErrorAction SilentlyContinue | ForEach-Object { $_.ProcessId })
    foreach ($id in $ids) {
        $one = Get-Process -Id $id -ErrorAction SilentlyContinue
        if ($one -and $one.MainWindowHandle -ne [IntPtr]::Zero -and [BSGrab]::IsWindow($one.MainWindowHandle)) { return $one }
    }
    return $null
}
function Test-Alive {
    if (-not $root.HasExited) { return $true }
    return @(Get-CimInstance Win32_Process -Filter "ParentProcessId=$ProcessId" -ErrorAction SilentlyContinue).Count -gt 0
}

$taken = 0
$windowAt = $null
$end = $null
while (Test-Alive) {
    $owner = Find-Window
    $now = Get-Date
    if ($owner) {
        $handle = $owner.MainWindowHandle
        if (-not $windowAt) {
            $windowAt = $now
            $end = $now.AddSeconds($Seconds)
            "grab: the window is there $([math]::Round(($now - $born).TotalSeconds, 1)) s after the process began ($($now.ToUniversalTime().ToString('HH:mm:ss.fff')) UTC), in process $($owner.Id)"
        }
        $rect = New-Object BSGrab+RECT
        [void][BSGrab]::GetClientRect($handle, [ref]$rect)
        $width = $rect.Right - $rect.Left
        $height = $rect.Bottom - $rect.Top
        if ($width -gt 16 -and $height -gt 16) {
            $bitmap = New-Object System.Drawing.Bitmap $width, $height
            $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
            $hung = [BSGrab]::IsHungAppWindow($handle)
            if ($hung) {
                $corner = New-Object BSGrab+POINT
                [void][BSGrab]::ClientToScreen($handle, [ref]$corner)
                try { $graphics.CopyFromScreen($corner.X, $corner.Y, 0, 0, (New-Object System.Drawing.Size $width, $height)); $ok = $true } catch { $ok = $false }
            } else {
                $hdc = $graphics.GetHdc()
                $ok = [BSGrab]::PrintWindow($handle, $hdc, 3)
                $graphics.ReleaseHdc($hdc)
            }
            $graphics.Dispose()
            if ($ok) {
                $since = ($now - $born).TotalSeconds
                $name = '{0}_{1:000}_{2:000.0}s_{3}{4}.jpg' -f $Prefix, $taken, $since, $now.ToUniversalTime().ToString('HHmmss'), $(if ($hung) { '_screen' } else { '' })
                $bitmap.Save((Join-Path $Out $name), $jpeg, $quality)
                $taken++
            }
            $bitmap.Dispose()
        }
        if ($now -ge $end) { break }
    }
    Start-Sleep -Milliseconds ([int]($Every * 1000))
}
"grab: $taken pictures in $Out ($Prefix); the game $(if (Test-Alive) { 'goes on' } else { 'has ended' })"
