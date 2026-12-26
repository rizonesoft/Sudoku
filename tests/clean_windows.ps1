[CmdletBinding()]
param(
    [string]$Archive = "",
    [string]$Sha256File = "",
    [string]$OutDir = "C:\job\out",
    [ValidateSet("", "new-file", "overwrite-file", "remove-file", "change-reg")]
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
            $props = Get-ItemProperty -LiteralPath $k -ErrorAction Stop
            foreach ($prop in $props.PSObject.Properties) {
                if ($prop.Name -like "PS*") { continue }
                $val = [string]$prop.Value
                $map["$k::$($prop.Name)"] = $val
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
        } elseif ($Before[$k] -ne $After[$k]) {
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
using System.Text;
using System.Runtime.InteropServices;

public static class SudokuWin32 {
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X; public int Y; }
    public delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumWindowsProc lpEnumFunc, IntPtr lParam);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint pid);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassNameW(IntPtr hWnd, StringBuilder name, int max);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern IntPtr PostMessageW(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool ScreenToClient(IntPtr hWnd, ref POINT pt);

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

function Invoke-SudokuRun([string]$ExePath, [bool]$PlayMove, [string]$ExpectCell = "") {
    $proc = Start-Process -FilePath $ExePath -PassThru
    $modules = @()
    $playedCell = ""
    try {
        $hwnd = Find-SudokuWindow -TargetPid $proc.Id -TimeoutSec 20
        if ($hwnd -eq [IntPtr]::Zero) {
            throw "Sudoku window did not appear for $ExePath"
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
            $pt = New-Object SudokuWin32+POINT
            $pt.X = $cx
            $pt.Y = $cy
            [SudokuWin32]::ScreenToClient($hwnd, [ref]$pt) | Out-Null
            $lparam = [IntPtr]((($pt.Y -band 0xFFFF) -shl 16) -bor ($pt.X -band 0xFFFF))
            [SudokuWin32]::PostMessageW($hwnd, 0x0200, [IntPtr]0, $lparam) | Out-Null
            [SudokuWin32]::PostMessageW($hwnd, 0x0201, [IntPtr]1, $lparam) | Out-Null
            [SudokuWin32]::PostMessageW($hwnd, 0x0202, [IntPtr]0, $lparam) | Out-Null
            [SudokuWin32]::PostMessageW($hwnd, 0x0100, [IntPtr]0x35, [IntPtr]0) | Out-Null
            [SudokuWin32]::PostMessageW($hwnd, 0x0101, [IntPtr]0x35, [IntPtr]0) | Out-Null
            Start-Sleep -Milliseconds 400
            $afterCells = Get-UiaCellNames $hwnd
            $playedCell = $afterCells | Where-Object { $_.StartsWith($prefix) -and $_ -match ", 5\b" } | Select-Object -First 1
            if (-not $playedCell) { throw "Playing digit 5 did not appear in UI Automation for $prefix" }
        }
        [SudokuWin32]::PostMessageW($hwnd, 0x0010, [IntPtr]0, [IntPtr]0) | Out-Null
        if (-not $proc.WaitForExit(15000)) {
            $proc.Kill()
            throw "Sudoku did not close within 15 seconds"
        }
        if ($proc.ExitCode -ne 0) {
            throw "Sudoku exited with $($proc.ExitCode)"
        }
    } finally {
        if (-not $proc.HasExited) { $proc.Kill() }
    }
    return @{ modules = $modules; played_cell = $playedCell }
}

# Self-test mode for proving the diff detects all four planted mutations.
if ($Plant) {
    $tmp = Join-Path ([IO.Path]::GetTempPath()) ("sudoku-plant-" + [guid]::NewGuid().ToString("N"))
    New-Item -ItemType Directory -Path $tmp | Out-Null
    $regKey = "HKCU:\Software\SudokuCleanTest-" + [guid]::NewGuid().ToString("N")
    New-Item -Path $regKey -Force | Out-Null
    try {
        Set-Content -Path (Join-Path $tmp "existing.txt") -Value "one" -NoNewline
        $fBefore = Get-FileSnapshot @($tmp)
        $rBefore = Get-RegSnapshot $regKey
        switch ($Plant) {
            "new-file" { Set-Content -Path (Join-Path $tmp "new.txt") -Value "two" -NoNewline }
            "overwrite-file" { Set-Content -Path (Join-Path $tmp "existing.txt") -Value "changed" -NoNewline }
            "remove-file" { Remove-Item -LiteralPath (Join-Path $tmp "existing.txt") -Force }
            "change-reg" { New-ItemProperty -Path $regKey -Name "Mark" -Value "1" -PropertyType String -Force | Out-Null }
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

# Control mode: measure what the clean VM and Notepad change on their own across the post-restore window.
if ($Control) {
    $roots = @($env:USERPROFILE, "C:\Users\Public")
    $regRoot = "HKCU:\"
    $started = Get-Date
    Say "control snapshot before"
    $f0 = Get-FileSnapshot $roots
    $r0 = Get-RegSnapshot $regRoot
    Say "control notepad run"
    $np = Start-Process -FilePath "notepad.exe" -PassThru
    Start-Sleep -Milliseconds 800
    if (-not $np.HasExited) {
        $np.CloseMainWindow() | Out-Null
        if (-not $np.WaitForExit(5000)) { $np.Kill() }
    }
    Start-Sleep -Milliseconds 1000
    $rem = $ControlWaitSec - ((Get-Date) - $started).TotalSeconds
    if ($rem -gt 0) {
        Say ("control settle {0:N0}s" -f $rem)
        Start-Sleep -Seconds ([int][math]::Ceiling($rem))
    }
    Say "control snapshot after"
    $f1 = Get-FileSnapshot $roots
    $r1 = Get-RegSnapshot $regRoot
    $controlChanges = @((Compare-Snapshot $f0 $f1) + (Compare-Snapshot $r0 $r1) | Where-Object { $_ })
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

# Learn Windows OS noise from launching and closing Notepad.
Say "snapshot baseline"
$f0 = Get-FileSnapshot $roots
$r0 = Get-RegSnapshot $regRoot
Say "notepad noise check"
$np = Start-Process -FilePath "notepad.exe" -PassThru
Start-Sleep -Milliseconds 800
if (-not $np.HasExited) {
    $np.CloseMainWindow() | Out-Null
    if (-not $np.WaitForExit(5000)) { $np.Kill() }
}
Start-Sleep -Milliseconds 1000
$f1 = Get-FileSnapshot $roots
$r1 = Get-RegSnapshot $regRoot
$notepadNoise = @((Compare-Snapshot $f0 $f1) + (Compare-Snapshot $r0 $r1) | Where-Object { $_ })
Say ("notepad noise entries: " + $notepadNoise.Count)

# Unpack into a path with a space and a non-English letter (outside Desktop to avoid IconLayouts churn).
$cafe = Join-Path $env:USERPROFILE "Sudoku Café"
if (Test-Path -LiteralPath $cafe) { Remove-Item -LiteralPath $cafe -Recurse -Force }
Expand-Archive -LiteralPath $Archive -DestinationPath $cafe -Force
$exe = Join-Path $cafe "Sudoku\Sudoku.exe"
$programSha = Get-Sha256Hex $exe
$appFolderBefore = Get-FileSnapshot @($cafe)

$fBase = $f1
$rBase = $r1
Say "first run (Sudoku Cafe)"
$run1 = Invoke-SudokuRun -ExePath $exe -PlayMove $true
$modules = $run1.modules
$playedCell = $run1.played_cell
Say ("played cell: " + $playedCell)
$appFolderAfter1 = Get-FileSnapshot @($cafe)
$folderDiff1 = @(Compare-Snapshot $appFolderBefore $appFolderAfter1 | Where-Object { $_ })
if ($folderDiff1.Count -ne 0) {
    throw ("Program folder changed after first run: " + ($folderDiff1 -join ", "))
}

$keptFile = Join-Path $env:LOCALAPPDATA "Sudoku\puzzle.sdk"
if (-not (Test-Path -LiteralPath $keptFile)) {
    throw "Kept puzzle file was not created at $keptFile"
}
Say "second run (restart persistence)"
$run2 = Invoke-SudokuRun -ExePath $exe -PlayMove $false -ExpectCell $playedCell
$modules2 = $run2.modules
$persistenceOk = $true

Say "snapshot after"
$fAfter = Get-FileSnapshot $roots
$rAfter = Get-RegSnapshot $regRoot
Remove-Item -LiteralPath $cafe -Recurse -Force

$allowedFiles = @(
    (Join-Path $env:LOCALAPPDATA "Sudoku\puzzle.sdk"),
    (Join-Path $env:LOCALAPPDATA "Sudoku\puzzle.sdk.lock")
)
$noiseSet = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
foreach ($item in $notepadNoise) { [void]$noiseSet.Add($item) }

# Windows 11 OS bookkeeping file and registry prefixes updated on process launch or clean-VM background provisioning.
$osFilePrefixes = @(
    (Join-Path $env:LOCALAPPDATA "Packages\Microsoft.WindowsNotepad_8wekyb3d8bbwe\"),
    (Join-Path $env:LOCALAPPDATA "Microsoft\Windows\Explorer\iconcache_"),
    (Join-Path $env:LOCALAPPDATA "Microsoft\Windows\Explorer\thumbcache_"),
    (Join-Path $env:LOCALAPPDATA "Microsoft\Windows\Caches\"),
    (Join-Path $env:LOCALAPPDATA "Microsoft\Windows\UsrClass.dat.LOG"),
    (Join-Path $env:USERPROFILE "NTUSER.DAT.LOG"),
    (Join-Path $env:LOCALAPPDATA "Microsoft\OneDrive\logs\")
)
$osBookkeepingPrefixes = @(
    "HKEY_CURRENT_USER\Software\Classes\Local Settings\Software\Microsoft\Windows\Shell\MuiCache",
    "HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Shell Extensions\Cached",
    "HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Search::InstalledWin32AppsRevision",
    "HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\PushNotifications\Backup\",
    "HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Explorer\UserAssist\",
    "HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Explorer\FeatureUsage\",
    "HKEY_CURRENT_USER\Software\Classes\AppX",
    "HKEY_CURRENT_USER\Software\Classes\Extensions\ContractId\Windows.BackgroundTasks\PackageId\",
    "HKEY_CURRENT_USER\Software\Classes\Local Settings\Software\Microsoft\Windows\CurrentVersion\AppModel\",
    "HKEY_CURRENT_USER\Software\Classes\Local Settings\Software\Microsoft\Windows\CurrentVersion\AppContainer\",
    "HKEY_CURRENT_USER\Software\Microsoft\OneDrive",
    "HKEY_CURRENT_USER\Software\Microsoft\Windows\Shell\Bags\1\Desktop::IconLayouts"
)

$osNoiseObserved = @()
$unexpected = @()
foreach ($entry in (Compare-Snapshot $fBase $fAfter | Where-Object { $_ })) {
    if ($noiseSet.Contains($entry)) { continue }
    $path = $entry.Substring($entry.IndexOf(":") + 1)
    if ($path.StartsWith($cafe, [StringComparison]::OrdinalIgnoreCase)) { continue }
    if ($allowedFiles -contains $path) { continue }
    $isOsFile = $false
    foreach ($prefix in $osFilePrefixes) {
        if ($path.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase)) {
            $isOsFile = $true
            break
        }
    }
    if ($isOsFile) {
        $osNoiseObserved += $entry
        continue
    }
    $unexpected += $entry
}
foreach ($entry in (Compare-Snapshot $rBase $rAfter | Where-Object { $_ })) {
    if ($noiseSet.Contains($entry)) { continue }
    $isOs = $false
    $regPath = $entry.Substring($entry.IndexOf(":") + 1)
    if ($regPath.StartsWith("Microsoft.PowerShell.Core\Registry::", [StringComparison]::OrdinalIgnoreCase)) {
        $regPath = $regPath.Substring("Microsoft.PowerShell.Core\Registry::".Length)
    }
    foreach ($prefix in $osBookkeepingPrefixes) {
        if ($regPath.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase)) {
            $isOs = $true
            break
        }
    }
    if ($isOs) {
        $osNoiseObserved += $entry
        continue
    }
    $unexpected += $entry
}

# Verify loaded modules belong only to Sudoku.exe or C:\Windows.
$badModules = @()
foreach ($m in ($modules + $modules2 | Sort-Object -Unique)) {
    if ($m -ieq $exe) { continue }
    if ($m.StartsWith("C:\Windows\", [StringComparison]::OrdinalIgnoreCase)) { continue }
    $badModules += $m
}
if ($badModules.Count -gt 0) {
    throw ("Unexpected loaded modules: " + ($badModules -join ", "))
}

# Verify running from a read-only folder succeeds without modifying it.
Say "read-only folder run"
$roDir = Join-Path $env:USERPROFILE "SudokuRO"
if (Test-Path -LiteralPath $roDir) {
    icacls $roDir /reset /T | Out-Null
    Remove-Item -LiteralPath $roDir -Recurse -Force
}
Expand-Archive -LiteralPath $Archive -DestinationPath $roDir -Force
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
try {
    Invoke-SudokuRun -ExePath (Join-Path $roDir "Sudoku\Sudoku.exe") -PlayMove $false | Out-Null
    $roOk = $true
} finally {
    icacls $roDir /reset /T | Out-Null
}
$roAfter = Get-FileSnapshot @($roDir)
$roDiff = @(Compare-Snapshot $roBefore $roAfter | Where-Object { $_ })
Remove-Item -LiteralPath $roDir -Recurse -Force
if (-not $roOk -or $roDiff.Count -ne 0) {
    throw ("Read-only folder run failed or changed files: " + ($roDiff -join ", "))
}

$result = [ordered]@{
    program_sha256 = $programSha
    archive_sha256 = $actual
    modules = @($modules | Sort-Object -Unique)
    notepad_noise = $notepadNoise
    os_noise_observed = $osNoiseObserved
    unexpected = $unexpected
    readonly_ok = $roOk
    persistence_ok = $persistenceOk
}
$result | ConvertTo-Json -Depth 4 | Set-Content -Path (Join-Path $OutDir "clean-result.json") -Encoding UTF8
if ($unexpected.Count -gt 0) {
    throw ("Unexpected profile or registry changes: " + ($unexpected -join ", "))
}
exit 0
