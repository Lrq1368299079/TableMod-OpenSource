# Regression probe for the "AppData is not writable" startup failure.
# It only runs when Roaming AppData is actually unwritable (for example, inside a
# restricted agent sandbox). In a normal user session it exits without launching
# anything, so it cannot pollute the real AppData.
param(
    [string]$Exe = (Join-Path $PSScriptRoot '..\dist\TableMod.exe'),
    [string]$TestRoot = (Join-Path $PSScriptRoot '..\build\fallback-test')
)
$ErrorActionPreference = 'Stop'
$Exe = [System.IO.Path]::GetFullPath($Exe)
$TestRoot = [System.IO.Path]::GetFullPath($TestRoot)

# 1) Only test when Roaming AppData is denied to this session.
$roamingParent = [Environment]::GetFolderPath('ApplicationData')
$roamingProbe = Join-Path $roamingParent ('TableModRoamProbe_' + [guid]::NewGuid().ToString('N').Substring(0, 6))
try {
    New-Item -ItemType Directory -Path $roamingProbe -ErrorAction Stop | Out-Null
    Remove-Item -LiteralPath $roamingProbe -Recurse -Force
    "SKIP  Roaming AppData is writable in this session; the fallback probe only runs where it is denied."
    exit 0
} catch {
    "SETUP Roaming AppData is denied as expected: $($_.Exception.Message)"
}

if (-not (Test-Path -LiteralPath $Exe)) { throw "missing exe: $Exe" }
New-Item -ItemType Directory -Path $TestRoot -Force | Out-Null
$testExe = Join-Path $TestRoot 'TableMod.exe'
Copy-Item -LiteralPath $Exe -Destination $testExe -Force
$createdDir = Join-Path $TestRoot 'TableModData'

Add-Type @'
using System; using System.Text; using System.Runtime.InteropServices; using System.Collections.Generic;
public static class TableModFallbackProbe {
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc p, IntPtr l);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L,T,R,B; }
  public static string[] List(uint pid){var a=new List<string>();EnumWindows((h,l)=>{uint p;GetWindowThreadProcessId(h,out p);if(p==pid){var c=new StringBuilder(256);GetClassName(h,c,256);RECT r;GetWindowRect(h,out r);a.Add(c+" vis="+IsWindowVisible(h)+" rect="+r.L+","+r.T+","+r.R+","+r.B);}return true;},IntPtr.Zero);return a.ToArray();}
  public static IntPtr Find(uint pid,string cls){IntPtr f=IntPtr.Zero;EnumWindows((h,l)=>{uint p;GetWindowThreadProcessId(h,out p);if(p==pid){var c=new StringBuilder(256);GetClassName(h,c,256);if(c.ToString()==cls){f=h;return false;}}return true;},IntPtr.Zero);return f;}
}
'@

$p = Start-Process -FilePath $testExe -PassThru -RedirectStandardOutput (Join-Path $TestRoot 'stdout.txt') -RedirectStandardError (Join-Path $TestRoot 'stderr.txt')
$ok = $true
try {
    Start-Sleep -Seconds 3
    $p.Refresh()
    "APP pid=$($p.Id) exited=$($p.HasExited)"
    if ($p.HasExited) { throw 'app exited during fallback startup' }
    [TableModFallbackProbe]::List([uint32]$p.Id) | ForEach-Object { "WINDOW $_" }
    $widget = [TableModFallbackProbe]::Find([uint32]$p.Id, 'TableMod.Widget')
    if ($widget -eq [IntPtr]::Zero) { throw 'widget window was not created' } else { 'PASS  widget window exists' }
    if (-not (Test-Path -LiteralPath (Join-Path $createdDir 'state.json'))) { throw 'fallback state.json was not created' } else { 'PASS  exe-side fallback TableModData\state.json exists' }
    "STATE_FILE=$(Get-Content -LiteralPath (Join-Path $createdDir 'state.json') -Raw | Out-String)"
    $controller = [TableModFallbackProbe]::Find([uint32]$p.Id, 'TableMod.Controller')
    if ($controller -ne [IntPtr]::Zero) { [void][TableModFallbackProbe]::PostMessage($controller, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) }
    if (-not $p.WaitForExit(5000)) { throw 'app did not exit on controller WM_CLOSE' } else { 'PASS  closed cleanly after fallback startup' }
    if (Test-Path -LiteralPath (Join-Path $roamingParent 'TableMod')) { throw 'unexpected Roaming TableMod directory' } else { 'PASS  Roaming AppData was not modified' }
    # 重启一次，确认下次启动会继续沿用已存在的便携数据目录。
    $stateBefore = ''
    for ($i = 0; $i -lt 20 -and [string]::IsNullOrWhiteSpace($stateBefore); $i++) {
        Start-Sleep -Milliseconds 100
        $stateBefore = Get-Content -LiteralPath (Join-Path $createdDir 'state.json') -Raw -ErrorAction SilentlyContinue
    }
    if ([string]::IsNullOrWhiteSpace($stateBefore)) { throw 'could not read state.json after first close' }
    $p = Start-Process -FilePath $testExe -PassThru -RedirectStandardOutput (Join-Path $TestRoot 'stdout2.txt') -RedirectStandardError (Join-Path $TestRoot 'stderr2.txt')
    Start-Sleep -Seconds 2
    $p.Refresh()
    if ($p.HasExited) { throw 'app exited on second fallback startup' }
    $widget2 = [TableModFallbackProbe]::Find([uint32]$p.Id, 'TableMod.Widget')
    if ($widget2 -eq [IntPtr]::Zero) { throw 'widget missing after second fallback startup' } else { 'PASS  second launch reuses the fallback data directory' }
    $stateAfter = Get-Content -LiteralPath (Join-Path $createdDir 'state.json') -Raw
    if ($stateBefore -ne $stateAfter) {
        throw 'fallback state changed unexpectedly on second launch'
    } else { 'PASS  fallback state.json is preserved across launch' }
    $controller2 = [TableModFallbackProbe]::Find([uint32]$p.Id, 'TableMod.Controller')
    if ($controller2 -ne [IntPtr]::Zero) { [void][TableModFallbackProbe]::PostMessage($controller2, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) }
    if (-not $p.WaitForExit(5000)) { throw 'second fallback instance did not close' } else { 'PASS  second fallback launch closed cleanly' }
}
catch {
    $ok = $false
    "FAIL  $($_.Exception.Message)"
}
finally {
    if ($p -and -not $p.HasExited) { $p.Kill() }
    if (Test-Path -LiteralPath $TestRoot) {
        $resolved = (Resolve-Path -LiteralPath $TestRoot).Path
        if ($resolved -eq $TestRoot -and $TestRoot.StartsWith([System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\build')))) {
            Remove-Item -LiteralPath $resolved -Recurse -Force
            "CLEAN removed $resolved"
        }
    }
}
if (-not $ok) { exit 1 }
"Fallback probe: PASS"
