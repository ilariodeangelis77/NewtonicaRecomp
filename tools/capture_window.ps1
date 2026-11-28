# Start a process, wait, capture its main window to PNG (PrintWindow), optionally click points first.
# Usage: capture_window.ps1 -Exe <path> -ArgList "<args>" -WorkDir <dir> -Out <png> [-Wait 15] [-Clicks "x,y;x,y"] [-Shots 1] [-Interval 3]
param([string]$Exe, [string]$ArgList, [string]$WorkDir, [string]$Out, [int]$Wait = 15,
      [string]$Clicks = "", [int]$Shots = 1, [int]$Interval = 3, [switch]$KeepRunning)
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public class W {
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  public struct RECT { public int L, T, R, B; }
  public struct POINT { public int X, Y; }
}
"@
$p = Start-Process -FilePath $Exe -ArgumentList $ArgList -WorkingDirectory $WorkDir -PassThru `
     -RedirectStandardOutput "$Out.log" -RedirectStandardError "$Out.err.log"
Start-Sleep -Seconds $Wait
$p.Refresh()
$h = $p.MainWindowHandle
if ($h -eq [IntPtr]::Zero -or $p.HasExited) { "no window (exited=$($p.HasExited))"; exit 1 }
$r = New-Object W+RECT; [W]::GetClientRect($h, [ref]$r) | Out-Null
$w = $r.R - $r.L; $hh = $r.B - $r.T
function Snap($file) {
  $bmp = New-Object System.Drawing.Bitmap $w, $hh
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $dc = $g.GetHdc(); [W]::PrintWindow($h, $dc, 3) | Out-Null; $g.ReleaseHdc($dc)   # client area + full content, own window only
  $bmp.Save($file, [System.Drawing.Imaging.ImageFormat]::Png); $g.Dispose(); $bmp.Dispose()
}
# Input is posted as window messages to THIS window only (never global mouse events).
if ($Clicks) {
  foreach ($c in $Clicks.Split(';')) {
    $xy = $c.Split(','); $lp = [IntPtr](([int]$xy[1] -shl 16) -bor ([int]$xy[0] -band 0xFFFF))
    [W]::PostMessage($h, 0x0200, [IntPtr]0, $lp) | Out-Null; Start-Sleep -Milliseconds 80   # WM_MOUSEMOVE
    [W]::PostMessage($h, 0x0201, [IntPtr]1, $lp) | Out-Null; Start-Sleep -Milliseconds 150  # WM_LBUTTONDOWN
    [W]::PostMessage($h, 0x0202, [IntPtr]0, $lp) | Out-Null                               # WM_LBUTTONUP
    Start-Sleep -Seconds 2
  }
}
for ($i = 0; $i -lt $Shots; $i++) {
  $f = if ($Shots -gt 1) { $Out -replace '\.png$', "_$i.png" } else { $Out }
  Snap $f; "saved $f ($w x $hh)"
  if ($i -lt $Shots - 1) { Start-Sleep -Seconds $Interval }
}
if (-not $KeepRunning) { Stop-Process -Id $p.Id -Force }
