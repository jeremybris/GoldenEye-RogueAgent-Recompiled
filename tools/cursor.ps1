# Runs the port (its test copy in out\sweep\0) in one display mode and reports, at each moment, the window's place, whether
# it is in front and whether the mouse cursor over it is drawn. It covers the screen while it runs.
# usage: powershell -File tools\cursor.ps1 -Mode borderless|fullscreen|windowed|none -At 14,20 [-Move 24,24.5] [-Level 1_80] [-Script f]
#   -F10  moments to press F10 (the settings panel). Only readings with the game in front count: other ports' tests (-Wait)
#   take the foreground too, so it starts when none runs, up to 45 s
#   none = no settings file, as on a first start;  -Move  moments to nudge the mouse by two pixels and back
param([string]$Mode = 'none', [string]$At = '14', [string]$Move = '', [string]$Level = '', [string]$Script = '', [string]$Extra = '', [string]$F10 = '', [string[]]$Wait = @('MXUnleashed', 'SpyHunterNTR', 'MXSuperfly', 'JadeEmpire', 'Shrek2'))
Add-Type @'
using System; using System.Runtime.InteropServices;
public class Cur {
    [StructLayout(LayoutKind.Sequential)] public struct Info { public int size, flags; public IntPtr cursor; public int x, y; }
    [DllImport("user32.dll")] public static extern bool GetCursorInfo(ref Info i);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, int[] r);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll")] public static extern int GetWindowLong(IntPtr h, int i);
    [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern void mouse_event(uint f, int x, int y, uint d, IntPtr e);
}
'@
[void][Cur]::SetProcessDPIAware()
$dir = Join-Path (Split-Path $PSScriptRoot -Parent) 'out\sweep\0'
$toml = Join-Path $dir 'settings.toml'
if ($Mode -eq 'none') { if (Test-Path $toml) { Remove-Item -LiteralPath $toml } }
else { [IO.File]::WriteAllText($toml, "display_mode = '$Mode'`n" + ($Extra -replace ',', "`n") + "`n") }
$env:GE_NO_MOVIES = '1'; $env:GE_LEVEL = $Level; $env:GE_INPUT_T0 = [string][DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
$env:GE_INPUT_SCRIPT = if ($Script) { (Resolve-Path $Script).Path } else { '' }
for ($n = 0; $n -lt 90 -and (Get-Process $Wait -ErrorAction SilentlyContinue); $n++) { Start-Sleep -Milliseconds 500 }
$was = New-Object Cur+Info; $was.size = [Runtime.InteropServices.Marshal]::SizeOf($was); [void][Cur]::GetCursorInfo([ref]$was)
$p = Start-Process (Join-Path $dir 'GoldenEyeRA.exe') -WorkingDirectory $dir -PassThru; $t = Get-Date
"$Mode, screen $([Cur]::GetSystemMetrics(0))x$([Cur]::GetSystemMetrics(1))"
$steps = @($At -split ',' | ForEach-Object { [pscustomobject]@{ T = [double]$_; K = 'see' } }) + @($Move -split ',' | Where-Object { $_ } | ForEach-Object { [pscustomobject]@{ T = [double]$_; K = 'move' } })
$steps += @($F10 -split ',' | Where-Object { $_ } | ForEach-Object { [pscustomobject]@{ T = [double]$_; K = 'f10' } })
[void][Cur]::SetCursorPos([Cur]::GetSystemMetrics(0) / 2, [Cur]::GetSystemMetrics(1) / 2)
foreach ($s in $steps | Sort-Object T) {
    $w = $s.T - ((Get-Date) - $t).TotalSeconds; if ($w -gt 0) { Start-Sleep -Milliseconds ([int]($w * 1000)) }
    if ($s.K -eq 'move') { [Cur]::mouse_event(1, 2, 0, 0, 0); Start-Sleep -Milliseconds 60; [Cur]::mouse_event(1, -2, 0, 0, 0); continue }
    if ($s.K -eq 'f10') { $p.Refresh(); [void][Cur]::PostMessage($p.MainWindowHandle, 0x104, [IntPtr]0x79, [IntPtr]1); continue }
    $p.Refresh(); if ($p.HasExited) { "$($s.T)s: ended"; break }
    $h = $p.MainWindowHandle; $r = New-Object int[] 4; [void][Cur]::GetWindowRect($h, $r)
    $i = New-Object Cur+Info; $i.size = [Runtime.InteropServices.Marshal]::SizeOf($i); [void][Cur]::GetCursorInfo([ref]$i)
    $over = $i.x -ge $r[0] -and $i.x -lt $r[2] -and $i.y -ge $r[1] -and $i.y -lt $r[3]
    $drawn = ($i.flags -band 1) -and $i.cursor -ne 0
    $fp = [uint32]0; [void][Cur]::GetWindowThreadProcessId([Cur]::GetForegroundWindow(), [ref]$fp); $front = (Get-Process -Id $fp -ErrorAction SilentlyContinue).ProcessName
    "{0}s: window {1} in front {2} frame {3} | cursor at {6},{7} over it {4}, drawn {5} (flags {8} shape {9})" -f $s.T, ($r -join ','), $front, [bool]([Cur]::GetWindowLong($h, -16) -band 0xC00000), $over, $drawn, $i.x, $i.y, $i.flags, $i.cursor
}
if (-not $p.HasExited) { [void]$p.CloseMainWindow(); if (-not $p.WaitForExit(4000)) { Stop-Process -Id $p.Id -Force } }
[void][Cur]::SetCursorPos($was.x, $was.y)
