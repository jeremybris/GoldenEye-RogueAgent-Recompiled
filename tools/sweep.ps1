# Starts the port in several levels, a few copies at a time, and saves one frame and the log of each.
# usage: powershell -File tools\sweep.ps1 -Levels 1_3,1_10 [-Seconds 14] [-Slots 3] [-Script analysis\in.txt]
# Every copy runs in its own folder under out\sweep (hard links to the build), and only the processes started here
# are closed. Results: analysis\sweep\<level>.png and .log
param([string]$Levels, [double]$Seconds = 14, [int]$Slots = 3, [string]$Script = '')
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System; using System.Runtime.InteropServices;
public class SweepNative { [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l); }
'@
$root = Split-Path $PSScriptRoot -Parent
$build = Join-Path $root 'out\build\release'
$dest = Join-Path $root 'analysis\sweep'; New-Item -ItemType Directory -Force $dest | Out-Null
$env:XBE_VERBOSE = '1'; $env:XBE_CAPTURE_DIR = 'capture'; $env:GE_NO_MOVIES = '1'
$env:GE_INPUT_SCRIPT = if ($Script) { (Resolve-Path $Script).Path } else { '' }
$env:GE_INPUT_T0 = ''
$all = $Levels -split ','
for ($i = 0; $i -lt $all.Count; $i += $Slots) {
    $runs = @()
    foreach ($level in $all[$i..([Math]::Min($i + $Slots, $all.Count) - 1)]) {
        $dir = Join-Path $root "out\sweep\$($runs.Count)"
        New-Item -ItemType Directory -Force (Join-Path $dir 'assets') | Out-Null
        foreach ($f in 'GoldenEyeRA.exe', 'GoldenEyeRA.dll', 'dxcompiler.dll', 'dxil.dll', 'assets\GoldenEye.iso') {
            $t = Join-Path $dir $f; if (Test-Path $t) { Remove-Item -LiteralPath $t -Force }
            New-Item -ItemType HardLink -Path $t -Target (Join-Path $build $f) | Out-Null
        }
        $s = "display_mode = 'windowed'`nwidth = 1280`nheight = 720`nrenderer = 'd3d12'`n"   # the tests' own, whatever the player has set
        [IO.File]::WriteAllText((Join-Path $dir 'settings.toml'), ($s -replace '(?m)^pause_on_focus_loss.*\r?\n', '') + "`npause_on_focus_loss = false`n")
        foreach ($d in 'capture', 'logs', 'CrashDumps') { $t = Join-Path $dir $d; if (Test-Path $t) { Remove-Item $t -Recurse -Force } }
        $env:GE_LEVEL = $level
        $p = Start-Process (Join-Path $dir 'GoldenEyeRA.exe') -WorkingDirectory $dir -PassThru
        $runs += [pscustomobject]@{ Level = $level; Dir = $dir; P = $p }
    }
    Start-Sleep -Milliseconds ([int]($Seconds * 1000))
    foreach ($r in $runs) {
        $r.P.Refresh()
        if ($r.P.HasExited) { continue }
        [void][SweepNative]::PostMessage($r.P.MainWindowHandle, 0x100, [IntPtr]0x72, [IntPtr]0)
        [void][SweepNative]::PostMessage($r.P.MainWindowHandle, 0x101, [IntPtr]0x72, [IntPtr]0)
    }
    Start-Sleep -Seconds 3
    foreach ($r in $runs) {
        $exit = if ($r.P.HasExited) { "EXITED code $($r.P.ExitCode)" } else { 'running' }
        $bmp = Get-ChildItem (Join-Path $r.Dir 'capture') -Recurse -Filter final.bmp -ErrorAction SilentlyContinue | Select-Object -First 1
        $png = Join-Path $dest "$($r.Level).png"; if (Test-Path $png) { Remove-Item $png }
        if ($bmp) { $img = [System.Drawing.Image]::FromFile($bmp.FullName); $img.Save($png, [System.Drawing.Imaging.ImageFormat]::Png); $img.Dispose() }
        if (-not $r.P.HasExited) { Stop-Process -Id $r.P.Id -Force; [void]$r.P.WaitForExit(5000) }
        $log = Get-ChildItem (Join-Path $r.Dir 'logs') -Filter *.log -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($log) { Copy-Item $log.FullName (Join-Path $dest "$($r.Level).log") -Force }
        $dump = if (Test-Path (Join-Path $r.Dir 'CrashDumps')) { ' CRASH DUMP' } else { '' }
        "$($r.Level): $exit, $(if ($bmp) { 'frame' } else { 'NO FRAME' })$dump"
    }
}
