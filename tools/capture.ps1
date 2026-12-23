# Put this short-lived host in a kill-on-close job before it can spawn Sudoku.
# Windows then contains every child, even if the renderer exits unexpectedly.
param($Program, $State, $Theme, $Folder, [int]$Milliseconds, $Size)
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System;
using System.Diagnostics;
using System.Runtime.InteropServices;

public static class CaptureJob {
    [DllImport("kernel32.dll", SetLastError=true)]
    static extern IntPtr CreateJobObject(IntPtr attributes, string name);
    [DllImport("kernel32.dll", SetLastError=true)]
    static extern bool SetInformationJobObject(IntPtr job, int kind, byte[] data, int length);
    [DllImport("kernel32.dll", SetLastError=true)]
    static extern bool AssignProcessToJobObject(IntPtr job, IntPtr process);
    public static void Enter() {
        IntPtr job = CreateJobObject(IntPtr.Zero, null);
        // JOBOBJECT_EXTENDED_LIMIT_INFORMATION starts with two LARGE_INTEGERs.
        byte[] info = new byte[IntPtr.Size == 8 ? 144 : 112];
        BitConverter.GetBytes(0x2000).CopyTo(info, 16);
        if (job == IntPtr.Zero || !SetInformationJobObject(job, 9, info, info.Length)
            || !AssignProcessToJobObject(job, Process.GetCurrentProcess().Handle))
            throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
        // The sole handle stays open until the host exits.
    }
}
'@
[CaptureJob]::Enter()
$info = New-Object System.Diagnostics.ProcessStartInfo
$info.FileName = $Program
$info.UseShellExecute = $false
$info.CreateNoWindow = $true
$info.Arguments = "--design-state $State --theme $Theme --out `"$Folder`""
if ($Size) { $info.Arguments += " --size $Size" }
$child = [System.Diagnostics.Process]::Start($info)
if (-not $child.WaitForExit($Milliseconds)) {
    [Console]::Error.WriteLine("Capture timed out after $Milliseconds ms")
    exit 124
}
if ($child.ExitCode -ne 0) {
    [Console]::Error.WriteLine("Renderer exited with Windows status $($child.ExitCode)")
    exit 1
}
exit 0
