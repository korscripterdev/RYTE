# Clicks inside the RYTE window at window-relative physical pixel coordinates (dev helper).
param([int]$X, [int]$Y, [switch]$Double, [string]$Keys)
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class WinClick {
	[DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
	[DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
	[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
	[DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
	[DllImport("user32.dll")] public static extern void mouse_event(int f, int dx, int dy, int d, int e);
	public struct RECT { public int Left, Top, Right, Bottom; }
}
"@
[WinClick]::SetProcessDPIAware() | Out-Null
$p = Get-Process RYTE | Select-Object -First 1
[WinClick]::SetForegroundWindow($p.MainWindowHandle) | Out-Null
Start-Sleep -Milliseconds 300
if ($PSBoundParameters.ContainsKey('X')) {
	$r = New-Object WinClick+RECT
	[WinClick]::GetWindowRect($p.MainWindowHandle, [ref]$r) | Out-Null
	[WinClick]::SetCursorPos($r.Left + $X, $r.Top + $Y) | Out-Null
	$n = if ($Double) { 2 } else { 1 }
	for ($i = 0; $i -lt $n; $i++) { [WinClick]::mouse_event(2, 0, 0, 0, 0); [WinClick]::mouse_event(4, 0, 0, 0, 0); Start-Sleep -Milliseconds 60 }
}
if ($Keys) {
	Add-Type -AssemblyName System.Windows.Forms
	Start-Sleep -Milliseconds 200
	[System.Windows.Forms.SendKeys]::SendWait($Keys)
}
