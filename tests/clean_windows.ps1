<#
Unpack Sudoku on a clean Windows, play, start it again and remove it, with nothing but what Windows brings.

tests/clean_windows.py runs this in the SDK's test machine. C:\job\in has the archive and digest.txt, which is the
digest of the record. What was found goes to C:\job\out\found.json, and the exit code is 0 when nothing is wrong.
#>
param([Parameter(Mandatory)] [string]$Archive, [switch]$Limited)
$ErrorActionPreference = 'Stop'
$InFolder, $OutFolder = 'C:\job\in', 'C:\job\out'
if ($env:USERNAME -ne 'tester' -or -not (Test-Path $InFolder)) { throw 'only in the test machine' }

# The machine turns itself off after a while and takes everything that was said with it, so this ends before that.
if (-not $Limited) {
    $said = "$OutFolder\stdout-run.txt"
    $run = Start-Process powershell.exe -PassThru -NoNewWindow -RedirectStandardOutput $said -RedirectStandardError "$OutFolder\stderr.txt" -ArgumentList @(
        '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $PSCommandPath, '-Archive', $Archive, '-Limited')
    [void]$run.Handle
    if ($run.WaitForExit(200000)) { exit $run.ExitCode }
    & taskkill.exe /F /T /PID $run.Id | Out-Null
    Write-Output 'WRONG it did not end within 200 seconds'
    exit 1
}

$wrong = New-Object Collections.Generic.List[string]
$rows = New-Object Collections.Generic.List[object]
function Row([string]$What, [string]$Value) { $rows.Add(@($What, $Value)); Write-Output "${What}: $Value" }

Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
Add-Type -TypeDefinition @'
using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Threading.Tasks;
using Microsoft.Win32;

public static class Clean {
    static string Hash(Stream data) {
        using (var sha = SHA256.Create()) return BitConverter.ToString(sha.ComputeHash(data)).Replace("-", "");
    }
    static void Walk(string folder, List<string> found, List<string> folders) {
        IEnumerable<string> entries;
        try { entries = Directory.GetFileSystemEntries(folder); } catch (UnauthorizedAccessException) { return; }
        foreach (var path in entries) {
            FileAttributes kind;
            try { kind = File.GetAttributes(path); } catch (IOException) { continue; }
            if ((kind & FileAttributes.Directory) == 0) { found.Add(path); continue; }
            folders.Add(path);
            if ((kind & FileAttributes.ReparsePoint) == 0) Walk(path, found, folders);
        }
    }
    /* Each folder, and each file with its length and SHA-256. Below one of `unread` the time of its last change is enough.
       One that Windows holds open has its length alone. */
    public static Dictionary<string, string> Files(string[] roots, string[] unread) {
        List<string> files = new List<string>(), folders = new List<string>();
        foreach (var root in roots) if (Directory.Exists(root)) Walk(root, files, folders);
        var said = new ConcurrentDictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        foreach (var folder in folders) said[folder + "\\"] = "folder";
        Parallel.ForEach(files, path => {
            try {
                var file = new FileInfo(path);
                long length = file.Length;
                if (unread.Any(folder => path.StartsWith(folder + "\\", StringComparison.OrdinalIgnoreCase))) { said[path] = length + " " + file.LastWriteTimeUtc.Ticks; return; }
                try {
                    using (var data = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                        said[path] = length + " " + Hash(data);
                } catch (IOException) { said[path] = length + " held"; }
                catch (UnauthorizedAccessException) { said[path] = length + " closed"; }
            } catch (FileNotFoundException) { }
        });
        return new Dictionary<string, string>(said, StringComparer.OrdinalIgnoreCase);
    }
    static void Keys(RegistryKey key, string path, Dictionary<string, string> said) {
        said[path + "\\"] = "key";
        foreach (var name in key.GetValueNames()) {
            object data = key.GetValue(name, null, RegistryValueOptions.DoNotExpandEnvironmentNames);
            var bytes = data as byte[];
            var texts = data as string[];
            said[path + "\\ : " + name] = key.GetValueKind(name) + " " +
                (bytes != null ? BitConverter.ToString(bytes) : texts != null ? string.Join("|", texts) : Convert.ToString(data));
        }
        foreach (var name in key.GetSubKeyNames()) {
            try {
                using (var below = key.OpenSubKey(name)) if (below != null) Keys(below, path + "\\" + name, said);
            } catch (System.Security.SecurityException) { said[path + "\\" + name + "\\"] = "closed"; }
        }
    }
    /* Each key of the person and each of its values. */
    public static Dictionary<string, string> Person() {
        var said = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        Keys(Registry.CurrentUser, "HKCU", said);
        return said;
    }
    public static string[] Changes(Dictionary<string, string> before, Dictionary<string, string> after) {
        var all = after.Where(e => !before.ContainsKey(e.Key)).Select(e => "new " + e.Key)
            .Concat(before.Where(e => !after.ContainsKey(e.Key)).Select(e => "gone " + e.Key))
            .Concat(after.Where(e => before.ContainsKey(e.Key) && before[e.Key] != e.Value).Select(e => "changed " + e.Key));
        return all.OrderBy(e => e, StringComparer.OrdinalIgnoreCase).ToArray();
    }

    [StructLayout(LayoutKind.Sequential)] struct Mouse { public int x, y; public uint data, flags, time; public IntPtr extra; }
    [StructLayout(LayoutKind.Sequential)] struct Keyboard { public ushort key, scan; public uint flags, time; public IntPtr extra; }
    [StructLayout(LayoutKind.Explicit)] struct Either { [FieldOffset(0)] public Mouse mouse; [FieldOffset(0)] public Keyboard keyboard; }
    [StructLayout(LayoutKind.Sequential)] struct Input { public uint type; public Either either; }
    [DllImport("user32.dll", SetLastError = true)] static extern uint SendInput(uint count, Input[] inputs, int size);
    [DllImport("user32.dll")] static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] static extern bool SetProcessDpiAwarenessContext(IntPtr context);
    [DllImport("user32.dll")] static extern bool SetForegroundWindow(IntPtr window);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    static void Send(Input one) {
        if (SendInput(1, new[] { one }, Marshal.SizeOf(typeof(Input))) != 1) throw new Exception("Windows took no input");
        System.Threading.Thread.Sleep(30);
    }
    public static void OwnPixels() { SetProcessDpiAwarenessContext(new IntPtr(-4)); }
    public static void Front(IntPtr window) { SetForegroundWindow(window); }
    public static void Click(int x, int y) {
        SetCursorPos(x, y);
        System.Threading.Thread.Sleep(30);
        foreach (uint flags in new uint[] { 2, 4 })
            Send(new Input { type = 0, either = new Either { mouse = new Mouse { flags = flags } } });
    }
    public static void Key(ushort key, bool up) {
        Send(new Input { type = 1, either = new Either { keyboard = new Keyboard { key = key, flags = up ? 2u : 0u } } });
    }
}
'@ -ReferencedAssemblies System.Core
[Clean]::OwnPixels()

function Wait-For([scriptblock]$What, [string]$Otherwise, [int]$Seconds = 30) {
    $end = (Get-Date).AddSeconds($Seconds)
    while ($true) {
        $got = & $What
        if ($got) { return $got }
        if ((Get-Date) -gt $end) { throw $Otherwise }
        Start-Sleep -Milliseconds 100
    }
}

# To read what Windows keeps for itself would take longer than this machine lives.
$unread = "$env:LOCALAPPDATA\Microsoft", $env:ProgramFiles, ${env:ProgramFiles(x86)}, $env:ProgramData
$looked = $env:USERPROFILE, $env:PUBLIC, $env:ProgramFiles, ${env:ProgramFiles(x86)}, $env:ProgramData
function Look { return @([Clean]::Files($looked, $unread), [Clean]::Person()) }
function Compare-Looks($Before, $After) { foreach ($i in 0..1) { [Clean]::Changes($Before[$i], $After[$i]) } }
# Where a change was made: the folder of a file, the key of a value.
function Get-Place([string]$Change) {
    $path = $Change -replace '^(new|gone|changed) ', ''
    if ($path -match '^(HKCU.*?)\\ : ') { return $Matches[1] }   # the name of a value has backslashes of its own
    $path = $path.TrimEnd('\')
    return $path.Substring(0, $path.LastIndexOf('\'))
}

# Where Windows writes for itself after a sign-in, with or without another program.
$windowsOwn = "$env:LOCALAPPDATA\Microsoft\", "$env:LOCALAPPDATA\Packages\", "$env:LOCALAPPDATA\Temp\BIT", "$env:APPDATA\Microsoft\",
    "$env:USERPROFILE\ntuser.", "$env:ProgramData\Microsoft\", "$env:ProgramData\USOShared\", "$env:ProgramFiles\WindowsApps",
    'HKCU\Software\Microsoft\', 'HKCU\Software\Classes\', 'HKCU\Software\RegisteredApplications\'
# Sudoku in a name or a value: as it is, as Explorer turns it for its list of what was used (ROT13), and in bytes.
$namesIt = 'sudoku|fhqbxh|73-00-75-00-64-00-6F-00-6B-00-75|53-00-75-00-64-00-6F-00-6B-00-75'
function Test-WindowsOwn([string]$Change, $Look, $Learned) {
    $path = $Change -replace '^(new|gone|changed) ', ''
    $value = "$($Look[0][$path]) $($Look[1][$path])"
    if ("$path $value" -match $namesIt) { return $Learned -contains (Get-Place $Change) }   # it says the same of Character Map
    foreach ($one in $windowsOwn) { if ($path.StartsWith($one, [StringComparison]::OrdinalIgnoreCase)) { return $true } }
    return $false
}

# The names and boxes that Windows' own UI Automation has of a window.
function Get-Elements([IntPtr]$Window) {
    $root = [Windows.Automation.AutomationElement]::FromHandle($Window)
    return $root.FindAll([Windows.Automation.TreeScope]::Descendants, [Windows.Automation.Condition]::TrueCondition)
}
function Get-Square([IntPtr]$Window, [string]$Pattern) {
    foreach ($one in Get-Elements $Window) { if ($one.Current.Name -match $Pattern) { return $one } }
}

function Start-Program([string]$Exe) {
    $program = Start-Process -FilePath $Exe -WorkingDirectory (Split-Path $Exe) -PassThru
    [void]$program.Handle   # or its exit code is gone with it
    [void](Wait-For { $program.Refresh(); $program.HasExited -or $program.MainWindowHandle -ne [IntPtr]::Zero } "$Exe shows no window")
    if ($program.HasExited) { throw "$Exe ended by itself with $($program.ExitCode)" }
    [Clean]::Front($program.MainWindowHandle)
    [void](Wait-For { [Clean]::GetForegroundWindow() -eq $program.MainWindowHandle } "$Exe does not come to the front")
    return $program
}
function Stop-Program($Program) {
    [Clean]::Key(0x12, $false); [Clean]::Key(0x73, $false); [Clean]::Key(0x73, $true); [Clean]::Key(0x12, $true)   # Alt and F4
    if (-not $Program.WaitForExit(15000)) { $Program.Kill(); throw 'it did not close' }
    if ($Program.ExitCode) { throw "it ended with $($Program.ExitCode)" }
}
# Every file that is loaded has to be the program or one of Windows.
function Test-Modules($Program, [string]$Exe) {
    $Program.Refresh()
    $loaded = @($Program.Modules | ForEach-Object { $_.FileName })
    foreach ($file in $loaded) {
        if ($file -ne $Exe -and -not $file.StartsWith("$env:windir\", [StringComparison]::OrdinalIgnoreCase)) { $wrong.Add("it loaded $file") }
    }
    return $loaded.Count
}

function Invoke-Test {
    $file = Join-Path $InFolder $Archive
    $digest = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash
    if ($digest -ne (Get-Content (Join-Path $InFolder 'digest.txt') -Raw).Trim()) { throw 'the archive is not that of the record' }
    $kept = "$env:LOCALAPPDATA\Sudoku\puzzle.sdk"
    if (Test-Path (Split-Path $kept)) { throw 'this Windows has had Sudoku before' }

    # What changes when any program runs, and whether each kind of change is seen.
    $plants = "$env:USERPROFILE\planted"
    [void](New-Item -ItemType Directory $plants)
    'was' | Set-Content "$plants\changed.txt"; 'was' | Set-Content "$plants\gone.txt"
    [void](New-Item 'HKCU:\Software\planted'); Set-ItemProperty 'HKCU:\Software\planted' value 'was'
    $first = Look
    'now' | Set-Content "$plants\changed.txt"; Remove-Item "$plants\gone.txt"; 'now' | Set-Content "$plants\new.txt"
    Set-ItemProperty 'HKCU:\Software\planted' value 'now'
    # Windows' own Notepad is an app of its Store and leaves other notes, so an ordinary program is started: Character Map.
    $home0 = "$env:USERPROFILE\Desktop\another"
    [void](New-Item -ItemType Directory "$home0\en-US")
    Copy-Item "$env:windir\System32\charmap.exe" $home0
    Copy-Item "$env:windir\System32\en-US\charmap.exe.mui" "$home0\en-US"   # its words, without which it does not start
    foreach ($time in 1, 2) { Stop-Program (Start-Program "$home0\charmap.exe") }
    Remove-Item -LiteralPath $home0 -Recurse -Force
    $second = Look
    $learned = @(Compare-Looks $first $second)
    foreach ($planted in "changed $plants\changed.txt", "gone $plants\gone.txt", "new $plants\new.txt", 'changed HKCU\Software\planted\ : value') {
        if ($learned -notcontains $planted) { throw "a planted change is not seen: $planted" }
    }
    $learned = @($learned | Where-Object { $_ -notmatch '\\planted\\' })
    Row 'Planted changes' 'a new, a changed and a removed file and a changed value, all four found'

    # A folder with a space and a letter that is not English, unpacked by Windows itself.
    $home1 = "$env:USERPROFILE\Desktop\Meine R$([char]0xE4)tsel"
    Expand-Archive -LiteralPath $file -DestinationPath $home1
    $exe = "$home1\Sudoku\Sudoku.exe"
    $whole = [Clean]::Files(@($home1), @())
    $program = Start-Program $exe
    $square = Wait-For { Get-Square $program.MainWindowHandle '^Row \d, column \d, empty' } 'no empty square came'
    $place = $square.Current.Name -replace ', empty.*', ''
    $box = $square.Current.BoundingRectangle
    [Clean]::Click([int]($box.X + $box.Width / 2), [int]($box.Y + $box.Height / 2))
    [Clean]::Key(0x35, $false); [Clean]::Key(0x35, $true)
    [void](Wait-For { Get-Square $program.MainWindowHandle "^$place, 5" } "5 did not come to $place")
    $modules = Test-Modules $program $exe
    Stop-Program $program
    $program = Start-Program $exe
    [void](Wait-For { Get-Square $program.MainWindowHandle "^$place, 5" } "the 5 at $place did not wait")
    Stop-Program $program
    Row 'Played' "5 by keyboard at $($place.ToLower()), chosen by mouse, still there after a new start"
    Row 'Loaded' "$modules files, each Sudoku.exe or one of Windows"
    foreach ($change in [Clean]::Changes($whole, [Clean]::Files(@($home1), @()))) { $wrong.Add("in its own folder: $change") }

    # A folder that nobody can write to.
    $home2 = "$env:USERPROFILE\Desktop\closed"
    Expand-Archive -LiteralPath $file -DestinationPath $home2
    & icacls.exe $home2 /deny "${env:USERNAME}:(OI)(CI)(WD,AD,WEA,WA,DC)" /Q | Out-Null
    $refused = $false
    try { 'x' | Set-Content "$home2\Sudoku\x.txt" } catch { $refused = $true }
    if (-not $refused) { throw 'the closed folder can be written to' }
    $whole = [Clean]::Files(@($home2), @())
    $program = Start-Program "$home2\Sudoku\Sudoku.exe"
    [void](Wait-For { Get-Square $program.MainWindowHandle "^$place, 5" } 'the puzzle is not there from a closed folder')
    Stop-Program $program
    foreach ($change in [Clean]::Changes($whole, [Clean]::Files(@($home2), @()))) { $wrong.Add("in the closed folder: $change") }
    & icacls.exe $home2 /remove:d $env:USERNAME /T /Q | Out-Null
    Row 'From a folder that nobody can write to' 'starts, and has the puzzle'

    # What README.txt says of the kept puzzle is what the program did.
    $said = Get-Content "$home1\Sudoku\README.txt" -Raw -Encoding UTF8
    if (-not $said.Contains('%LOCALAPPDATA%\Sudoku\puzzle.sdk')) { $wrong.Add('README.txt names another place for the puzzle') }

    Remove-Item -LiteralPath $home1, $home2 -Recurse -Force
    $third = Look
    $places2 = @($learned | ForEach-Object { Get-Place $_ } | Sort-Object -Unique)
    $theirs = "new $env:LOCALAPPDATA\Sudoku\", "new $kept", "new $kept.lock"
    $notes, $left = 0, @()
    foreach ($change in Compare-Looks $second $third) {
        if ($theirs -contains $change) { $left += $change }
        elseif (Test-WindowsOwn $change $third $places2) { $notes++; if ($change -match $namesIt) { Write-Output "Windows noted: $change" } }
        else { $wrong.Add($change) }
    }
    if ($left -notcontains "new $kept") { $wrong.Add("no puzzle was kept at $kept") }
    Row 'Left behind' 'the kept puzzle and its lock, and nothing else'
    Row 'What Windows wrote for itself' "$notes changes, and it names Sudoku only where it also names Character Map"
}

try { Invoke-Test } catch { $wrong.Add("$($_.Exception.Message) (line $($_.InvocationInfo.ScriptLineNumber))") }
finally { Get-Process Sudoku -ErrorAction SilentlyContinue | Stop-Process -Force }
$windows = Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion'
$found = @{ wrong = $wrong.ToArray(); rows = $rows.ToArray(); machine = "a clean Windows 11, build $($windows.CurrentBuild).$($windows.UBR), without a network" }
[IO.File]::WriteAllText("$OutFolder\found.json", (ConvertTo-Json $found -Depth 4))
foreach ($one in $wrong) { Write-Output "WRONG $one" }
exit [int]($wrong.Count -ne 0)
