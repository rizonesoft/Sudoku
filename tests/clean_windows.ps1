[CmdletBinding()]
param(
    [string]$Archive = "",
    [string]$Sha256File = "",
    [string]$OutDir = "C:\job\out",
    [ValidateSet("", "new-file", "overwrite-file", "remove-file", "change-reg", "empty-reg-key", "ps-value", "case-reg")]
    [string]$Plant = "",
    [switch]$Control,
    [int]$ControlWaitSec = 120
)
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)

function Get-Sha256Hex([string]$Path) {
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        $stream = [System.IO.File]::Open($Path, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, [System.IO.FileShare]::ReadWrite)
        try {
            $hash = $sha.ComputeHash($stream)
            return ([System.BitConverter]::ToString($hash) -replace "-", "").ToLowerInvariant()
        } finally {
            $stream.Dispose()
        }
    } finally {
        $sha.Dispose()
    }
}

function Get-FileSnapshot([string[]]$Roots) {
    $map = @{}
    foreach ($root in $Roots) {
        if (-not (Test-Path -LiteralPath $root)) { continue }
        # WORKAROUND: OS profile contains NTFS compatibility junctions and ACL-protected folders.
        Get-ChildItem -LiteralPath $root -Recurse -File -Force -ErrorAction SilentlyContinue | ForEach-Object {
            $p = $_.FullName
            $len = $_.Length
            try {
                $h = Get-Sha256Hex $p
                $map[$p] = "${len}:${h}"
            } catch [System.IO.IOException] {
                $map[$p] = "${len}:locked"
            } catch [System.UnauthorizedAccessException] {
                $map[$p] = "${len}:locked"
            }
        }
    }
    return $map
}

function Say([string]$Msg) { Write-Host ("clean: {0} {1}" -f (Get-Date -Format "HH:mm:ss"), $Msg) }

function ConvertTo-Rot13([string]$Text) {
    $sb = New-Object System.Text.StringBuilder
    foreach ($ch in $Text.ToCharArray()) {
        $code = [int][char]$ch
        if ($code -ge 65 -and $code -le 90) {
            [void]$sb.Append([char]((($code - 65 + 13) % 26) + 65))
        } elseif ($code -ge 97 -and $code -le 122) {
            [void]$sb.Append([char]((($code - 97 + 13) % 26) + 97))
        } else {
            [void]$sb.Append($ch)
        }
    }
    return $sb.ToString()
}

function Get-RegSnapshot([string]$RootKey) {
    $map = @{}
    if (-not (Test-Path -LiteralPath $RootKey)) { return $map }
    $keys = @($RootKey)
    # WORKAROUND: HKCU contains OS-protected subkeys inaccessible to non-elevated users.
    Get-ChildItem -LiteralPath $RootKey -Recurse -ErrorAction SilentlyContinue | ForEach-Object {
        $keys += $_.PSPath
    }
    foreach ($k in $keys) {
        try {
            $rk = Get-Item -LiteralPath $k -ErrorAction Stop
            $map["$k::<KEY>"] = "exists"
            foreach ($vn in $rk.GetValueNames()) {
                $raw = $rk.GetValue($vn, "", [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames)
                $val = if ($raw -is [array]) { [string]::Join("|", $raw) } else { [string]$raw }
                $map["$k::$vn"] = $val
            }
        } catch {
            # Unreadable system subkey; leave out of diff.
        }
    }
    return $map
}

function Compare-Snapshot([hashtable]$Before, [hashtable]$After) {
    $changes = New-Object System.Collections.Generic.List[string]
    foreach ($k in $After.Keys) {
        if (-not $Before.ContainsKey($k)) {
            $changes.Add("new:$k")
        } elseif ($Before[$k] -cne $After[$k]) {
            $changes.Add("changed:$k")
        }
    }
    foreach ($k in $Before.Keys) {
        if (-not $After.ContainsKey($k)) {
            $changes.Add("removed:$k")
        }
    }
    return ,@($changes)
}

function Find-SudokuWindow([int]$TargetPid, [int]$TimeoutSec = 15) {
    $deadline = (Get-Date).AddSeconds($TimeoutSec)
    while ((Get-Date) -lt $deadline) {
        $found = [SudokuWin32]::FindByPid($TargetPid)
        if ($found -ne [IntPtr]::Zero) { return $found }
        Start-Sleep -Milliseconds 100
    }
    return [IntPtr]::Zero
}

Add-Type -TypeDefinition @"
using System;
using System.Collections.Generic;
using System.Text;
using System.Runtime.InteropServices;

public static class SudokuWin32 {
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X; public int Y; }
    [StructLayout(LayoutKind.Sequential)] public struct MOUSEINPUT {
        public int dx; public int dy; public uint mouseData; public uint dwFlags; public uint time; public IntPtr dwExtraInfo;
    }
    [StructLayout(LayoutKind.Sequential)] public struct KEYBDINPUT {
        public ushort wVk; public ushort wScan; public uint dwFlags; public uint time; public IntPtr dwExtraInfo;
    }
    [StructLayout(LayoutKind.Sequential)] public struct HARDWAREINPUT {
        public uint uMsg; public ushort wParamL; public ushort wParamH;
    }
    [StructLayout(LayoutKind.Explicit, Size = 40)] public struct INPUT {
        [FieldOffset(0)] public uint type;
        [FieldOffset(8)] public MOUSEINPUT mi;
        [FieldOffset(8)] public KEYBDINPUT ki;
        [FieldOffset(8)] public HARDWAREINPUT hi;
    }
    public delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumWindowsProc lpEnumFunc, IntPtr lParam);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint pid);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassNameW(IntPtr hWnd, StringBuilder name, int max);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern IntPtr PostMessageW(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool BringWindowToTop(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern int GetSystemMetrics(int nIndex);
    [DllImport("user32.dll", SetLastError = true)] public static extern uint SendInput(uint nInputs, INPUT[] pInputs, int cbSize);
    [DllImport("user32.dll")] public static extern bool ScreenToClient(IntPtr hWnd, ref POINT pt);
    [DllImport("ntdll.dll")] public static extern int NtQueryInformationProcess(IntPtr hProcess, int pic, byte[] pbi, int cb, out int retLen);
    [DllImport("kernel32.dll", SetLastError = true)] public static extern bool ReadProcessMemory(IntPtr hProcess, IntPtr baseAddr, byte[] buf, IntPtr size, out IntPtr read);

    private static byte[] ReadMem(IntPtr hProcess, long addr, int size) {
        byte[] buf = new byte[size];
        IntPtr read;
        if (!ReadProcessMemory(hProcess, new IntPtr(addr), buf, new IntPtr(size), out read)) {
            throw new InvalidOperationException("ReadProcessMemory failed at 0x" + addr.ToString("x") + " err=" + Marshal.GetLastWin32Error());
        }
        return buf;
    }

    public static Dictionary<string, string> GetProcessEnv(IntPtr hProcess) {
        byte[] pbi = new byte[48];
        int retLen;
        int status = NtQueryInformationProcess(hProcess, 0, pbi, 48, out retLen);
        if (status != 0) throw new InvalidOperationException("NtQueryInformationProcess failed: 0x" + status.ToString("x"));
        long peb = BitConverter.ToInt64(pbi, 8);
        long paramsPtr = BitConverter.ToInt64(ReadMem(hProcess, peb + 0x20, 8), 0);
        long envPtr = BitConverter.ToInt64(ReadMem(hProcess, paramsPtr + 0x80, 8), 0);
        var raw = new List<byte>();
        for (int off = 0; off < 256 * 1024; off += 4096) {
            byte[] chunk = ReadMem(hProcess, envPtr + off, 4096);
            raw.AddRange(chunk);
            bool found = false;
            for (int i = 0; i + 3 < raw.Count; i += 2) {
                if (raw[i] == 0 && raw[i + 1] == 0 && raw[i + 2] == 0 && raw[i + 3] == 0) {
                    raw.RemoveRange(i + 2, raw.Count - (i + 2));
                    found = true;
                    break;
                }
            }
            if (found) break;
        }
        string text = Encoding.Unicode.GetString(raw.ToArray());
        var dict = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        foreach (string part in text.Split('\0')) {
            int eq = part.IndexOf('=');
            if (eq > 0) dict[part.Substring(0, eq)] = part.Substring(eq + 1);
        }
        return dict;
    }

    public static void NativeClick(int screenX, int screenY) {
        int vx = GetSystemMetrics(76); // SM_XVIRTUALSCREEN
        int vy = GetSystemMetrics(77); // SM_YVIRTUALSCREEN
        int vw = Math.Max(1, GetSystemMetrics(78)); // SM_CXVIRTUALSCREEN
        int vh = Math.Max(1, GetSystemMetrics(79)); // SM_CYVIRTUALSCREEN
        int ax = (int)(((long)(screenX - vx) * 65535L) / Math.Max(1, vw - 1));
        int ay = (int)(((long)(screenY - vy) * 65535L) / Math.Max(1, vh - 1));
        INPUT[] inputs = new INPUT[3];
        inputs[0].type = 0; inputs[0].mi = new MOUSEINPUT { dx = ax, dy = ay, dwFlags = 0xC001 }; // MOVE | VIRTUALDESK | ABSOLUTE
        inputs[1].type = 0; inputs[1].mi = new MOUSEINPUT { dx = ax, dy = ay, dwFlags = 0x0002 }; // LEFTDOWN
        inputs[2].type = 0; inputs[2].mi = new MOUSEINPUT { dx = ax, dy = ay, dwFlags = 0x0004 }; // LEFTUP
        uint sent = SendInput((uint)inputs.Length, inputs, Marshal.SizeOf(typeof(INPUT)));
        if (sent != inputs.Length) throw new InvalidOperationException("SendInput mouse sent " + sent + "/" + inputs.Length);
    }

    public static void NativeKey(ushort vk) {
        INPUT[] inputs = new INPUT[2];
        inputs[0].type = 1; inputs[0].ki = new KEYBDINPUT { wVk = vk, dwFlags = 0 };
        inputs[1].type = 1; inputs[1].ki = new KEYBDINPUT { wVk = vk, dwFlags = 0x0002 }; // KEYUP
        uint sent = SendInput((uint)inputs.Length, inputs, Marshal.SizeOf(typeof(INPUT)));
        if (sent != inputs.Length) throw new InvalidOperationException("SendInput key sent " + sent + "/" + inputs.Length);
    }

    public static IntPtr FindByPid(int targetPid) {
        IntPtr match = IntPtr.Zero;
        EnumWindows((h, l) => {
            uint pid;
            GetWindowThreadProcessId(h, out pid);
            if (pid == (uint)targetPid && IsWindowVisible(h)) {
                var sb = new StringBuilder(64);
                GetClassNameW(h, sb, 64);
                if (sb.ToString() == "ImpossibleSDK.Window") {
                    match = h;
                    return false;
                }
            }
            return true;
        }, IntPtr.Zero);
        return match;
    }
}
"@

function Get-UiaCellNames([IntPtr]$Hwnd) {
    Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
    $root = [System.Windows.Automation.AutomationElement]::FromHandle($Hwnd)
    $all = $root.FindAll(
        [System.Windows.Automation.TreeScope]::Subtree,
        [System.Windows.Automation.Condition]::TrueCondition
    )
    $names = New-Object System.Collections.Generic.List[string]
    foreach ($el in $all) {
        $n = $el.Current.Name
        if ($n -and $n -match "^Row [1-9], column [1-9], ") {
            $names.Add($n)
        }
    }
    return ,@($names)
}

function Test-LockFree([string]$LockPath) {
    if (-not (Test-Path -LiteralPath $LockPath)) { return $true }
    try {
        $fs = [System.IO.File]::Open($LockPath, [System.IO.FileMode]::Open, [System.IO.FileAccess]::ReadWrite, [System.IO.FileShare]::None)
        $fs.Dispose()
        return $true
    } catch {
        return $false
    }
}

function Invoke-SudokuRun([string]$ExePath, [string]$IsolatedHome, [bool]$PlayMove, [string]$ExpectCell = "", [bool]$ExpectExistingKept = $false) {
    $keptDir = Join-Path $IsolatedHome "Sudoku"
    $keptFile = Join-Path $keptDir "puzzle.sdk"
    $lockFile = Join-Path $keptDir "puzzle.sdk.lock"
    $defaultKept = Join-Path $env:LOCALAPPDATA "Sudoku\puzzle.sdk"
    if (-not (Test-LockFree $lockFile)) {
        throw "Lock file is already held before launch: $lockFile"
    }
    # Clear any stale free lock file so subsequent creation is attributable to THIS launch.
    if (Test-Path -LiteralPath $lockFile) {
        Remove-Item -LiteralPath $lockFile -Force
    }
    if (Test-Path -LiteralPath $lockFile) {
        throw "Could not remove old lock file before launch: $lockFile"
    }
    if (-not $ExpectExistingKept -and (Test-Path -LiteralPath $keptFile)) {
        throw "Unexpected pre-existing kept file before fresh run: $keptFile"
    }
    if ($ExpectExistingKept -and -not (Test-Path -LiteralPath $keptFile)) {
        throw "Expected existing kept file before restart: $keptFile"
    }
    $hadDefaultKept = Test-Path -LiteralPath $defaultKept

    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $ExePath
    $psi.WorkingDirectory = Split-Path -Parent $ExePath
    $psi.UseShellExecute = $false
    $psi.EnvironmentVariables["LOCALAPPDATA"] = $IsolatedHome
    $psi.EnvironmentVariables["USERPROFILE"] = $IsolatedHome
    $proc = [System.Diagnostics.Process]::Start($psi)
    $modules = @()
    $playedCell = ""
    try {
        $hwnd = Find-SudokuWindow -TargetPid $proc.Id -TimeoutSec 20
        if ($hwnd -eq [IntPtr]::Zero) {
            throw "Sudoku window did not appear for $ExePath"
        }
        # Confirm live process PEB env roots and that THIS launch created its lock inside IsolatedHome.
        $wantHome = [System.IO.Path]::GetFullPath($IsolatedHome).TrimEnd('\')
        $liveEnv = [SudokuWin32]::GetProcessEnv($proc.Handle)
        foreach ($envKey in @("LOCALAPPDATA", "USERPROFILE")) {
            $gotVal = if ($liveEnv.ContainsKey($envKey)) { [System.IO.Path]::GetFullPath($liveEnv[$envKey]).TrimEnd('\') } else { "" }
            if ($gotVal -ine $wantHome) {
                throw "Child process $envKey='$gotVal' does not match isolated folder '$wantHome'"
            }
        }
        $waitEnd = (Get-Date).AddSeconds(15)
        $lockTouched = $false
        while ((Get-Date) -lt $waitEnd) {
            if (Test-Path -LiteralPath $lockFile) {
                $lockTouched = $true
                break
            }
            Start-Sleep -Milliseconds 50
        }
        if (-not $lockTouched) {
            throw "Sudoku did not create puzzle.sdk.lock in isolated folder $IsolatedHome"
        }
        if (-not $ExpectExistingKept) {
            $keptEnd = (Get-Date).AddSeconds(15)
            $keptReady = $false
            while ((Get-Date) -lt $keptEnd) {
                if (Test-Path -LiteralPath $keptFile) {
                    $keptReady = $true
                    break
                }
                Start-Sleep -Milliseconds 50
            }
            if (-not $keptReady) {
                throw "Sudoku did not create puzzle.sdk in isolated folder $IsolatedHome"
            }
        }
        if (-not $hadDefaultKept -and (Test-Path -LiteralPath $defaultKept)) {
            throw "Sudoku wrote to the VM default LOCALAPPDATA instead of isolated folder: $defaultKept"
        }
        Start-Sleep -Milliseconds 600
        $proc.Refresh()
        foreach ($m in $proc.Modules) {
            $modules += $m.FileName
        }
        if ($ExpectCell) {
            $afterCells = Get-UiaCellNames $hwnd
            if ($afterCells -notcontains $ExpectCell) {
                throw "Restart did not restore cell '$ExpectCell'"
            }
        }
        if ($PlayMove) {
            $beforeCells = Get-UiaCellNames $hwnd
            $empty = $beforeCells | Where-Object { $_ -match ", empty" } | Select-Object -First 1
            if (-not $empty) { throw "No empty cell found via UI Automation" }
            if ($empty -notmatch "^(Row [1-9], column [1-9], )") {
                throw "Unexpected cell name: $empty"
            }
            $prefix = $Matches[1]
            Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
            $root = [System.Windows.Automation.AutomationElement]::FromHandle($hwnd)
            $cond = New-Object System.Windows.Automation.PropertyCondition(
                [System.Windows.Automation.AutomationElement]::NameProperty, $empty
            )
            $target = $root.FindFirst([System.Windows.Automation.TreeScope]::Subtree, $cond)
            if (-not $target) { throw "Could not re-find cell '$empty'" }
            $rect = $target.Current.BoundingRectangle
            $cx = [int]($rect.Left + $rect.Width / 2)
            $cy = [int]($rect.Top + $rect.Height / 2)
            [SudokuWin32]::BringWindowToTop($hwnd) | Out-Null
            [SudokuWin32]::SetForegroundWindow($hwnd) | Out-Null
            Start-Sleep -Milliseconds 200
            [SudokuWin32]::NativeClick($cx, $cy)
            Start-Sleep -Milliseconds 150
            [SudokuWin32]::NativeKey([uint16]0x35)
            $pollEnd = (Get-Date).AddSeconds(5)
            while ((Get-Date) -lt $pollEnd) {
                $afterCells = Get-UiaCellNames $hwnd
                $playedCell = $afterCells | Where-Object { $_.StartsWith($prefix) -and $_ -match ", 5\b" } | Select-Object -First 1
                if ($playedCell) { break }
                Start-Sleep -Milliseconds 100
            }
            if (-not $playedCell) { throw "Playing digit 5 via native SendInput did not appear in UI Automation for $prefix" }
        }
        [SudokuWin32]::PostMessageW($hwnd, 0x0010, [IntPtr]0, [IntPtr]0) | Out-Null
        if (-not $proc.WaitForExit(15000)) {
            $proc.Kill()
            throw "Sudoku did not close within 15 seconds"
        }
        if ($proc.ExitCode -ne 0) {
            throw "Sudoku exited with $($proc.ExitCode)"
        }
        if (-not (Test-LockFree $lockFile)) {
            throw "Lock file is still held after close: $lockFile"
        }
        if ($PlayMove -and -not (Test-Path -LiteralPath $keptFile)) {
            throw "Kept puzzle file was not created at $keptFile"
        }
    } finally {
        if (-not $proc.HasExited) { $proc.Kill() }
    }
    $keptRel = $keptFile.Substring($IsolatedHome.Length).TrimStart('\')
    return @{ modules = $modules; played_cell = $playedCell; kept_path = "%LOCALAPPDATA%\$keptRel" }
}

# Self-test mode for proving the diff detects all four planted mutations.
if ($Plant) {
    $tmp = Join-Path ([IO.Path]::GetTempPath()) ("sudoku-plant-" + [guid]::NewGuid().ToString("N"))
    New-Item -ItemType Directory -Path $tmp | Out-Null
    $regKey = "HKCU:\Software\SudokuCleanTest-" + [guid]::NewGuid().ToString("N")
    New-Item -Path $regKey -Force | Out-Null
    try {
        Set-Content -Path (Join-Path $tmp "existing.txt") -Value "one" -NoNewline
        New-ItemProperty -Path $regKey -Name "CaseKey" -Value "abc" -PropertyType String -Force | Out-Null
        $fBefore = Get-FileSnapshot @($tmp)
        $rBefore = Get-RegSnapshot $regKey
        switch ($Plant) {
            "new-file" { Set-Content -Path (Join-Path $tmp "new.txt") -Value "two" -NoNewline }
            "overwrite-file" { Set-Content -Path (Join-Path $tmp "existing.txt") -Value "changed" -NoNewline }
            "remove-file" { Remove-Item -LiteralPath (Join-Path $tmp "existing.txt") -Force }
            "change-reg" { New-ItemProperty -Path $regKey -Name "Mark" -Value "1" -PropertyType String -Force | Out-Null }
            "empty-reg-key" { New-Item -Path (Join-Path $regKey "EmptySub") -Force | Out-Null }
            "ps-value" { New-ItemProperty -Path $regKey -Name "PSCustomFlag" -Value "1" -PropertyType String -Force | Out-Null }
            "case-reg" { Set-ItemProperty -Path $regKey -Name "CaseKey" -Value "ABC" }
        }
        $fDiff = Compare-Snapshot $fBefore (Get-FileSnapshot @($tmp))
        $rDiff = Compare-Snapshot $rBefore (Get-RegSnapshot $regKey)
        $all = @($fDiff) + @($rDiff) | Where-Object { $_ }
        if ($all.Count -eq 0) { throw "planted mutation '$Plant' was not detected" }
        Write-Host ("detected:" + ($all -join ","))
        exit 0
    } finally {
        if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force }
        if (Test-Path -Path $regKey) { Remove-Item -Path $regKey -Recurse -Force }
    }
}

New-Item -ItemType Directory -Path $OutDir -Force | Out-Null

function Invoke-NoiseApps {
    Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
    $ctrlDir = Join-Path $env:USERPROFILE ("SudokuCtrlProbe-" + [guid]::NewGuid().ToString("N"))
    New-Item -ItemType Directory -Path $ctrlDir -Force | Out-Null
    $ctrlProbe = Join-Path $ctrlDir "probe.exe"
    $probeSource = @"
using System;
using System.Reflection;
using System.Windows.Forms;

[assembly: AssemblyTitle("Clean Probe")]
[assembly: AssemblyDescription("Clean Probe")]
[assembly: AssemblyCompany("Clean Probe Co")]

static class CleanProbeProgram {
    [STAThread]
    static void Main() {
        var f = new Form();
        f.Text = "Clean Probe";
        f.Width = 320;
        f.Height = 200;
        Application.Run(f);
    }
}
"@
    try {
        Add-Type -TypeDefinition $probeSource `
            -ReferencedAssemblies @("System.Windows.Forms", "System.Drawing") `
            -OutputAssembly $ctrlProbe `
            -OutputType WindowsApplication
        foreach ($ctrlApp in @("notepad.exe", $ctrlProbe)) {
            if ($ctrlApp -eq $ctrlProbe) {
                $psi = New-Object System.Diagnostics.ProcessStartInfo
                $psi.FileName = $ctrlApp
                $psi.WorkingDirectory = $ctrlDir
                $psi.UseShellExecute = $false
                $cp = [System.Diagnostics.Process]::Start($psi)
            } else {
                $cp = Start-Process -FilePath $ctrlApp -PassThru
            }
            $hwnd = [IntPtr]::Zero
            $deadline = (Get-Date).AddSeconds(5)
            while ((Get-Date) -lt $deadline -and -not $cp.HasExited) {
                $cp.Refresh()
                if ($cp.MainWindowHandle -ne [IntPtr]::Zero) {
                    $hwnd = $cp.MainWindowHandle
                    break
                }
                Start-Sleep -Milliseconds 100
            }
            if ($ctrlApp -eq $ctrlProbe) {
                Say ("probe window handle: " + $hwnd)
            }
            if ($hwnd -ne [IntPtr]::Zero) {
                if ($ctrlApp -eq $ctrlProbe) {
                    [SudokuWin32]::BringWindowToTop($hwnd) | Out-Null
                    [SudokuWin32]::SetForegroundWindow($hwnd) | Out-Null
                    Start-Sleep -Milliseconds 200
                }
                try {
                    $elem = [System.Windows.Automation.AutomationElement]::FromHandle($hwnd)
                    if ($ctrlApp -eq $ctrlProbe) {
                        $rect = $elem.Current.BoundingRectangle
                        if ($rect.Width -gt 0 -and $rect.Height -gt 0) {
                            [SudokuWin32]::NativeClick(
                                [int]($rect.Left + $rect.Width / 2),
                                [int]($rect.Top + $rect.Height / 2)
                            )
                            Start-Sleep -Milliseconds 150
                            [SudokuWin32]::NativeKey([uint16]0x41)
                        }
                        $null = $elem.FindAll(
                            [System.Windows.Automation.TreeScope]::Subtree,
                            [System.Windows.Automation.Condition]::TrueCondition
                        )
                    }
                } catch {
                    # Ignore UIA probe errors on control apps.
                }
            }
            Start-Sleep -Milliseconds 1200
            if (-not $cp.HasExited) {
                $cp.CloseMainWindow() | Out-Null
                if (-not $cp.WaitForExit(5000)) { $cp.Kill() }
            }
        }
        # Windows 11 notepad.exe hands off to packaged Notepad.exe; stop any lingering instance before baseline.
        foreach ($procName in @("Notepad", "probe")) {
            # WORKAROUND: Get-Process throws when no process matches; ignore missing processes.
            $procs = @(Get-Process -Name $procName -ErrorAction SilentlyContinue)
            foreach ($p in $procs) {
                if (-not $p.HasExited) {
                    $p.CloseMainWindow() | Out-Null
                    if (-not $p.WaitForExit(3000) -and -not $p.HasExited) {
                        try {
                            Stop-Process -Id $p.Id -Force -ErrorAction Stop
                        } catch [Microsoft.PowerShell.Commands.ProcessCommandException] {
                            # Process exited between check and Stop-Process.
                        }
                    }
                }
            }
        }
        Start-Sleep -Seconds 3
    } finally {
        if (Test-Path -LiteralPath $ctrlDir) {
            Remove-Item -LiteralPath $ctrlDir -Recurse -Force
        }
    }
}

# Control mode: measure what the clean VM and Notepad change on their own across the post-restore window.
if ($Control) {
    $roots = @($env:USERPROFILE, "C:\Users\Public")
    $regRoot = "HKCU:\"
    $started = Get-Date
    Say "control snapshot before"
    $f0 = Get-FileSnapshot $roots
    $r0 = Get-RegSnapshot $regRoot
    Say "control notepad+probe run"
    Invoke-NoiseApps
    Say "control snapshot baseline"
    $fBase = Get-FileSnapshot $roots
    $rBase = Get-RegSnapshot $regRoot
    Start-Sleep -Seconds 15
    Say "control snapshot mid"
    $fMid = Get-FileSnapshot $roots
    $rMid = Get-RegSnapshot $regRoot
    $rem = $ControlWaitSec - ((Get-Date) - $started).TotalSeconds
    if ($rem -gt 0) {
        Say ("control settle {0:N0}s" -f $rem)
        Start-Sleep -Seconds ([int][math]::Ceiling($rem))
    }
    Say "control snapshot end"
    $fEnd = Get-FileSnapshot $roots
    $rEnd = Get-RegSnapshot $regRoot
    $controlChanges = @(
        (Compare-Snapshot $f0 $fBase) +
        (Compare-Snapshot $r0 $rBase) +
        (Compare-Snapshot $fBase $fMid) +
        (Compare-Snapshot $rBase $rMid) +
        (Compare-Snapshot $fBase $fEnd) +
        (Compare-Snapshot $rBase $rEnd) +
        (Compare-Snapshot $f0 $fEnd) +
        (Compare-Snapshot $r0 $rEnd) |
        Where-Object { $_ } |
        Sort-Object -Unique
    )
    Say ("control changes: " + $controlChanges.Count)
    $controlResult = [ordered]@{
        control_changes = $controlChanges
    }
    $controlResult | ConvertTo-Json -Depth 4 | Set-Content -Path (Join-Path $OutDir "control-result.json") -Encoding UTF8
    exit 0
}

if (-not $Archive) {
    $zip = Get-ChildItem -Path "C:\job\in" -Filter "Sudoku-*.zip" | Select-Object -First 1
    if (-not $zip) { throw "No Sudoku archive found in C:\job\in" }
    $Archive = $zip.FullName
}
if (-not $Sha256File) {
    $sha = Get-ChildItem -Path "C:\job\in" -Filter "*.sha256" | Select-Object -First 1
    if (-not $sha) { throw "No .sha256 file found in C:\job\in" }
    $Sha256File = $sha.FullName
}

$expected = ((Get-Content -LiteralPath $Sha256File -Raw).Trim() -split "\s+")[0].ToLowerInvariant()
$actual = Get-Sha256Hex $Archive
if ($actual -ne $expected) {
    throw "Archive SHA-256 mismatch before unpack: got $actual, expected $expected"
}

$roots = @($env:USERPROFILE, "C:\Users\Public")
$regRoot = "HKCU:\"

# Learn Windows OS noise from launching and closing Notepad and Charmap (which triggers MuiCache).
Say "snapshot baseline"
$f0 = Get-FileSnapshot $roots
$r0 = Get-RegSnapshot $regRoot
Say "notepad+probe noise check"
Invoke-NoiseApps
$f1 = Get-FileSnapshot $roots
$r1 = Get-RegSnapshot $regRoot
$notepadNoise = @((Compare-Snapshot $f0 $f1) + (Compare-Snapshot $r0 $r1) | Where-Object { $_ })
$muiNoise = @($notepadNoise | Where-Object { $_ -match "Shell\\MuiCache" })
$uaNoise = @($notepadNoise | Where-Object { $_ -match "Explorer\\UserAssist\\" })
Say ("notepad+probe noise entries: " + $notepadNoise.Count + " (muicache: " + $muiNoise.Count + ", userassist: " + $uaNoise.Count + ")")
if ($muiNoise.Count -gt 0) {
    Say ("muicache entries: " + ($muiNoise -join "; "))
}
if ($uaNoise.Count -gt 0) {
    Say ("userassist entries: " + ($uaNoise -join "; "))
}

# Unpack into a path with a space and a non-English letter (outside Desktop to avoid IconLayouts churn).
$cafe = Join-Path $env:USERPROFILE "Sudoku Café"
$isoCafe = Join-Path $env:TEMP ("sudoku-iso-cafe-" + [guid]::NewGuid().ToString("N"))
$isoRO = Join-Path $env:TEMP ("sudoku-iso-ro-" + [guid]::NewGuid().ToString("N"))
if (Test-Path -LiteralPath $cafe) { Remove-Item -LiteralPath $cafe -Recurse -Force }
New-Item -ItemType Directory -Path $isoCafe -Force | Out-Null
New-Item -ItemType Directory -Path $isoRO -Force | Out-Null
Expand-Archive -LiteralPath $Archive -DestinationPath $cafe -Force
$exe = Join-Path $cafe "Sudoku\Sudoku.exe"
$programSha = Get-Sha256Hex $exe
$appFolderBefore = Get-FileSnapshot @($cafe)

$fBase = $f1
$rBase = $r1
Say "first run (Sudoku Cafe)"
$run1 = Invoke-SudokuRun -ExePath $exe -IsolatedHome $isoCafe -PlayMove $true
$modules = $run1.modules
$playedCell = $run1.played_cell
Say ("played cell: " + $playedCell)
$appFolderAfter1 = Get-FileSnapshot @($cafe)
$folderDiff1 = @(Compare-Snapshot $appFolderBefore $appFolderAfter1 | Where-Object { $_ })
if ($folderDiff1.Count -ne 0) {
    throw ("Program folder changed after first run: " + ($folderDiff1 -join ", "))
}

Say "second run (restart persistence)"
$run2 = Invoke-SudokuRun -ExePath $exe -IsolatedHome $isoCafe -PlayMove $false -ExpectCell $playedCell -ExpectExistingKept $true
$modules2 = $run2.modules
$persistenceOk = $true

# Verify running from a read-only folder succeeds with play, restart persistence, and no writes.
Say "read-only folder run"
$roDir = Join-Path $env:USERPROFILE "SudokuRO"
if (Test-Path -LiteralPath $roDir) {
    icacls $roDir /reset /T | Out-Null
    Remove-Item -LiteralPath $roDir -Recurse -Force
}
Expand-Archive -LiteralPath $Archive -DestinationPath $roDir -Force
$roExe = Join-Path $roDir "Sudoku\Sudoku.exe"
$roBefore = Get-FileSnapshot @($roDir)
icacls $roDir /inheritance:r /grant:r "${env:USERNAME}:(OI)(CI)RX" "SYSTEM:(OI)(CI)F" "Administrators:(OI)(CI)F" | Out-Null
$roProbe = Join-Path $roDir "Sudoku\probe.txt"
$writeBlocked = $false
try {
    [System.IO.File]::WriteAllText($roProbe, "nope")
} catch [System.UnauthorizedAccessException] {
    $writeBlocked = $true
}
if (-not $writeBlocked) {
    icacls $roDir /reset /T | Out-Null
    throw "Read-only folder unexpectedly allowed writes"
}
$roOk = $false
$roModules1 = @()
$roModules2 = @()
try {
    $roRun1 = Invoke-SudokuRun -ExePath $roExe -IsolatedHome $isoRO -PlayMove $true
    $roModules1 = $roRun1.modules
    $roRun2 = Invoke-SudokuRun -ExePath $roExe -IsolatedHome $isoRO -PlayMove $false -ExpectCell $roRun1.played_cell -ExpectExistingKept $true
    $roModules2 = $roRun2.modules
    $roOk = $true
} finally {
    icacls $roDir /reset /T | Out-Null
}
$roAfter = Get-FileSnapshot @($roDir)
$roDiff = @(Compare-Snapshot $roBefore $roAfter | Where-Object { $_ })
if (-not $roOk -or $roDiff.Count -ne 0) {
    Remove-Item -LiteralPath $roDir -Recurse -Force
    Remove-Item -LiteralPath $cafe -Recurse -Force
    Remove-Item -LiteralPath $isoCafe -Recurse -Force
    Remove-Item -LiteralPath $isoRO -Recurse -Force
    throw ("Read-only folder run failed or changed files: " + ($roDiff -join ", "))
}

# Verify loaded modules across ALL 4 runs belong only to Sudoku.exe or C:\Windows.
$allModules = @($modules + $modules2 + $roModules1 + $roModules2 | Sort-Object -Unique)
$badModules = @()
foreach ($m in $allModules) {
    if ($m -ieq $exe -or $m -ieq $roExe) { continue }
    if ($m.StartsWith("C:\Windows\", [StringComparison]::OrdinalIgnoreCase)) { continue }
    $badModules += $m
}
if ($badModules.Count -gt 0) {
    throw ("Unexpected loaded modules: " + ($badModules -join ", "))
}

Say "snapshot after"
$fAfter = Get-FileSnapshot $roots
$rAfter = Get-RegSnapshot $regRoot
Remove-Item -LiteralPath $cafe -Recurse -Force
Remove-Item -LiteralPath $roDir -Recurse -Force
Remove-Item -LiteralPath $isoCafe -Recurse -Force
Remove-Item -LiteralPath $isoRO -Recurse -Force

$allowedFiles = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
foreach ($af in @(
    (Join-Path $isoCafe "Sudoku\puzzle.sdk"),
    (Join-Path $isoCafe "Sudoku\puzzle.sdk.lock"),
    (Join-Path $isoRO "Sudoku\puzzle.sdk"),
    (Join-Path $isoRO "Sudoku\puzzle.sdk.lock")
)) { [void]$allowedFiles.Add($af) }

$noiseSet = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
$sawMuiCache = $false
foreach ($item in $notepadNoise) {
    [void]$noiseSet.Add($item)
    if ($item -match "Shell\\MuiCache::.*probe\.exe") {
        $sawMuiCache = $true
    }
}
$allowedMui = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
if ($sawMuiCache) {
    $muiPrefix = "HKEY_CURRENT_USER\Software\Classes\Local Settings\Software\Microsoft\Windows\Shell\MuiCache::"
    foreach ($mv in @(
        "${muiPrefix}<KEY>",
        "${muiPrefix}${exe}.FriendlyAppName",
        "${muiPrefix}${exe}.ApplicationCompany",
        "${muiPrefix}${roExe}.FriendlyAppName",
        "${muiPrefix}${roExe}.ApplicationCompany",
        "${muiPrefix}LangID"
    )) { [void]$allowedMui.Add($mv) }
}
$uaControlTokens = @(
    (ConvertTo-Rot13 "probe.exe"),
    (ConvertTo-Rot13 "notepad.exe"),
    (ConvertTo-Rot13 "WindowsNotepad")
)
$observedUaGuids = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
$uaControlPattern = "Explorer\\UserAssist\\(\{[^}]+\})\\Count::.*(" + (($uaControlTokens | ForEach-Object { [regex]::Escape($_) }) -join "|") + ")"
foreach ($item in $notepadNoise) {
    if ($item -match $uaControlPattern) {
        [void]$observedUaGuids.Add($Matches[1])
    }
}
$allowedUserAssist = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
$exeRot13 = ConvertTo-Rot13 $exe
$roExeRot13 = ConvertTo-Rot13 $roExe
$uaSessionRot13 = ConvertTo-Rot13 "UEME_CTLSESSION"
foreach ($guid in $observedUaGuids) {
    $uaPrefix = "HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Explorer\UserAssist\${guid}\Count::"
    foreach ($uv in @(
        "${uaPrefix}<KEY>",
        "${uaPrefix}${uaSessionRot13}",
        "${uaPrefix}${exeRot13}",
        "${uaPrefix}${roExeRot13}"
    )) { [void]$allowedUserAssist.Add($uv) }
}

$osNoiseObserved = @()
$unexpected = @()
foreach ($entry in (Compare-Snapshot $fBase $fAfter | Where-Object { $_ })) {
    if ($noiseSet.Contains($entry)) {
        $osNoiseObserved += $entry
        continue
    }
    $path = $entry.Substring($entry.IndexOf(":") + 1)
    if ($path.StartsWith($cafe, [StringComparison]::OrdinalIgnoreCase)) { continue }
    if ($path.StartsWith($roDir, [StringComparison]::OrdinalIgnoreCase)) { continue }
    if ($allowedFiles.Contains($path)) { continue }
    $unexpected += $entry
}
foreach ($entry in (Compare-Snapshot $rBase $rAfter | Where-Object { $_ })) {
    if ($noiseSet.Contains($entry)) {
        $osNoiseObserved += $entry
        continue
    }
    $regPath = $entry.Substring($entry.IndexOf(":") + 1)
    if ($regPath.StartsWith("Microsoft.PowerShell.Core\Registry::", [StringComparison]::OrdinalIgnoreCase)) {
        $regPath = $regPath.Substring("Microsoft.PowerShell.Core\Registry::".Length)
    }
    if ($allowedMui.Contains($regPath)) {
        $osNoiseObserved += $entry
        continue
    }
    if ($allowedUserAssist.Contains($regPath)) {
        $osNoiseObserved += $entry
        continue
    }
    $unexpected += $entry
}

$result = [ordered]@{
    program_sha256 = $programSha
    archive_sha256 = $actual
    modules = $allModules
    notepad_noise = $notepadNoise
    os_noise_observed = $osNoiseObserved
    unexpected = $unexpected
    readonly_ok = $roOk
    persistence_ok = $persistenceOk
    kept_path = $run1.kept_path
}
$result | ConvertTo-Json -Depth 4 | Set-Content -Path (Join-Path $OutDir "clean-result.json") -Encoding UTF8
if ($unexpected.Count -gt 0) {
    foreach ($u in $unexpected) {
        $uPath = $u.Substring($u.IndexOf(":") + 1)
        if ($fBase.ContainsKey($uPath) -or $fAfter.ContainsKey($uPath)) {
            $bVal = if ($fBase.ContainsKey($uPath)) { $fBase[$uPath] } else { "<absent>" }
            $aVal = if ($fAfter.ContainsKey($uPath)) { $fAfter[$uPath] } else { "<absent>" }
            Say ("diag file " + $u + " base=" + $bVal + " after=" + $aVal)
        }
    }
    throw ("Unexpected profile or registry changes: " + ($unexpected -join ", "))
}
exit 0
