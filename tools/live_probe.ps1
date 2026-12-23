# Live probe for TableMod: launches the real exe, measures a one-minute idle window,
# verifies single-instance behaviour, then closes the app through WM_CLOSE.
param(
    [string]$Exe = (Join-Path $PSScriptRoot '..\dist\TableMod.exe'),
    [string]$DataDir = (Join-Path $PSScriptRoot '..\build\live-probe-data'),
    [int]$IdleSeconds = 65,
    [switch]$TestAutoStart
)
$ErrorActionPreference = 'Stop'
$Exe = [System.IO.Path]::GetFullPath($Exe)
$DataDir = [System.IO.Path]::GetFullPath($DataDir)
New-Item -ItemType Directory -Path $DataDir -Force | Out-Null

Add-Type @'
using System; using System.Text; using System.Runtime.InteropServices; using System.Collections.Generic;
public static class TableModProbe {
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc p, IntPtr l);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L,T,R,B; }
  public static string[] List(uint pid) {
    var result=new List<string>();
    EnumWindows((h,l)=>{ uint p; GetWindowThreadProcessId(h,out p); if(p==pid){ var c=new StringBuilder(256); var t=new StringBuilder(256); GetClassName(h,c,256); GetWindowText(h,t,256); RECT r; GetWindowRect(h,out r); result.Add(c+"|"+IsWindowVisible(h)+"|"+r.L+","+r.T+","+r.R+","+r.B+"|"+t); } return true; }, IntPtr.Zero);
    return result.ToArray();
  }
  public static IntPtr FindByClass(uint pid, string cls) {
    IntPtr found=IntPtr.Zero;
    EnumWindows((h,l)=>{ uint p; GetWindowThreadProcessId(h,out p); if(p==pid){ var c=new StringBuilder(256); GetClassName(h,c,256); if(c.ToString()==cls){ found=h; return false; } } return true; }, IntPtr.Zero);
    return found;
  }
  public static string ClassOf(IntPtr h) { var c=new StringBuilder(256); GetClassName(h,c,256); return c.ToString(); }
}
'@

function Get-ClassWindows([uint32]$ProcessId) {
    $lines = [TableModProbe]::List($ProcessId)
    foreach ($line in $lines) {
        $parts = $line -split '\|', 4
        if ($parts[0] -like 'TableMod.*') { [pscustomobject]@{ Class=$parts[0]; Visible=($parts[1] -eq 'True'); Rect=$parts[2]; Title=$parts[3] } }
    }
}

$out = Join-Path $DataDir 'stdout.txt'
$err = Join-Path $DataDir 'stderr.txt'
$runKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
$hadAutoStartValue = $false
try { $hadAutoStartValue = $null -ne (Get-ItemProperty -Path $runKey -Name 'TableMod' -ErrorAction Stop) } catch { $hadAutoStartValue = $false }
$autoCreated = $false
$p = Start-Process -FilePath $Exe -ArgumentList '--data-dir', $DataDir -PassThru -RedirectStandardOutput $out -RedirectStandardError $err
try {
    Start-Sleep -Seconds 3
    $p.Refresh()
    "APP pid=$($p.Id) exited=$($p.HasExited) session=$($p.SessionId)"
    $windows = Get-ClassWindows $p.Id
    $windows | Format-Table -AutoSize | Out-String | Write-Output
    $widget = $windows | Where-Object Class -eq 'TableMod.Widget'
    if (-not $widget -or -not $widget.Visible) { throw 'widget is not visible' }
    $controller = [TableModProbe]::FindByClass([uint32]$p.Id, 'TableMod.Controller')
    if ($controller -eq [IntPtr]::Zero) { throw 'controller window not found' }

    $p.Refresh()
    $ws0 = [math]::Round($p.WorkingSet64 / 1MB, 2)
    $priv0 = [math]::Round($p.PrivateMemorySize64 / 1MB, 2)
    $cpu0 = $p.TotalProcessorTime.TotalSeconds
    $threads = $p.Threads.Count
    $handles = $p.HandleCount
    "IDLE_START workingSetMB=$ws0 privateMB=$priv0 threads=$threads handles=$handles cpuSeconds=$cpu0"
    Start-Sleep -Seconds $IdleSeconds
    $p.Refresh()
    $ws1 = [math]::Round($p.WorkingSet64 / 1MB, 2)
    $priv1 = [math]::Round($p.PrivateMemorySize64 / 1MB, 2)
    $cpu1 = $p.TotalProcessorTime.TotalSeconds
    $usedCpu = [math]::Round($cpu1 - $cpu0, 4)
    $avg = [math]::Round((($cpu1 - $cpu0) / $IdleSeconds) * 100, 4)
    "IDLE_END seconds=$IdleSeconds workingSetMB=$ws1 privateMB=$priv1 threads=$($p.Threads.Count) handles=$($p.HandleCount) cpuUsedSeconds=$usedCpu avgCpuPercent=$avg"
    "CPU_TOTAL=" + $p.CPU

    # Second instance should hand over to the first and exit quickly.
    $p2 = Start-Process -FilePath $Exe -ArgumentList '--data-dir', $DataDir -PassThru -RedirectStandardOutput (Join-Path $DataDir 'second-out.txt') -RedirectStandardError (Join-Path $DataDir 'second-err.txt')
    $secondExited = $p2.WaitForExit(5000)
    "SECOND_INSTANCE exited=$secondExited code=$($p2.ExitCode)"
    if (-not $secondExited) { $p2.Kill() }
    Start-Sleep -Milliseconds 900
    $windows2 = Get-ClassWindows $p.Id
    $windows2 | Format-Table -AutoSize | Out-String | Write-Output
    if (-not ($windows2 | Where-Object { $_.Class -eq 'TableMod.Manager' -and $_.Visible })) { throw 'manager did not open after second instance handoff' }
    $p.Refresh()
    "AFTER_MANAGER workingSetMB=$([math]::Round($p.WorkingSet64 / 1MB, 2)) privateMB=$([math]::Round($p.PrivateMemorySize64 / 1MB, 2)) cpuSeconds=$($p.TotalProcessorTime.TotalSeconds)"

    if (-not $TestAutoStart) {
        'AUTOSTART_TEST skipped (run with -TestAutoStart in a normal user session to verify the HKCU Run entry)'
    } elseif (-not $hadAutoStartValue) {
        # WM_COMMAND 106 = toggle HKCU Run entry. Turn it on, verify, then turn it off.
        $autoPost1 = [TableModProbe]::PostMessage($controller, 0x0111, [IntPtr]106, [IntPtr]::Zero)
        Start-Sleep -Milliseconds 700
        $valueOn = (Get-ItemProperty -Path $runKey -Name 'TableMod' -ErrorAction SilentlyContinue).TableMod
        if ($valueOn) { $autoCreated = $true }
        "AUTOSTART_ON posted=$autoPost1 present=$([bool]$valueOn) value=[$valueOn] pointsToExe=$($valueOn -like ('*' + $Exe + '*'))"
        $autoPost2 = [TableModProbe]::PostMessage($controller, 0x0111, [IntPtr]106, [IntPtr]::Zero)
        Start-Sleep -Milliseconds 700
        $valueOff = (Get-ItemProperty -Path $runKey -Name 'TableMod' -ErrorAction SilentlyContinue).TableMod
        "AUTOSTART_OFF posted=$autoPost2 present=$([bool]$valueOff)"
        if (-not $valueOff) { $autoCreated = $false }
    } else {
        'AUTOSTART_TEST skipped because a pre-existing TableMod Run value was present'
    }

    # WM_CLOSE to the hidden controller performs the normal shutdown path.
    $posted = [TableModProbe]::PostMessage($controller, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
    $exited = $p.WaitForExit(7000)
    "CLOSE posted=$posted exited=$exited code=$(if($exited){$p.ExitCode}else{'n/a'})"
    if (-not $exited) { throw 'app did not exit on controller WM_CLOSE' }
    $state = Join-Path $DataDir 'state.json'
    "STATE_EXISTS=$(Test-Path $state) STATE_LENGTH=$((Get-Item $state).Length)"
    $stdout = if (Test-Path $out) { Get-Content $out -Raw } else { '' }
    $stderr = if (Test-Path $err) { Get-Content $err -Raw } else { '' }
    "STDOUT=[$stdout] STDERR=[$stderr]"
    $runValue = (Get-ItemProperty -Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' -Name 'TableMod' -ErrorAction SilentlyContinue)
    "AUTOSTART_VALUE_PRESENT=$($null -ne $runValue)"
}
finally {
    if ($autoCreated) { Remove-ItemProperty -Path $runKey -Name 'TableMod' -ErrorAction SilentlyContinue }
    if ($p -and -not $p.HasExited) { $p.Kill() }
}
