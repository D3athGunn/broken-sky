
function Assert-RunName([string]$Word, [string]$What) {
    if ($Word -notmatch '^[A-Za-z0-9][A-Za-z0-9_.-]*$' -or $Word.Contains('..')) { throw "$What '$Word' is not one plain word (letters, digits, _ . -)" }
}

function Test-PlainItem($Item, [switch]$Folder) {
    return $Item -and ([bool]$Item.PSIsContainer -eq [bool]$Folder) -and -not ($Item.Attributes -band [IO.FileAttributes]::ReparsePoint)
}

function Use-RunFolder([string]$Online, [string]$Name, [string]$Mark, [string[]]$Files) {
    $online = [IO.Path]::GetFullPath($Online)
    foreach ($part in @((Split-Path $online), $online)) {
        if (-not (Test-Path -LiteralPath $part)) { New-Item -ItemType Directory $part | Out-Null }
        if (-not (Test-PlainItem (Get-Item -LiteralPath $part -Force) -Folder)) { throw "$part is a link or not a folder: a run's folder must be in the checkout's own Saved\Online" }
    }
    $folder = Join-Path $online $Name
    $markPath = Join-Path $folder $Mark
    if (Test-Path -LiteralPath $folder) {
        if (-not (Test-PlainItem (Get-Item -LiteralPath $folder -Force) -Folder)) { throw "$folder is not a plain folder: choose another -Name" }
        $markItem = Get-Item -LiteralPath $markPath -Force -ErrorAction SilentlyContinue
        if (-not (Test-PlainItem $markItem) -or ((Get-Content -LiteralPath $markPath -Raw) -replace '\s+$', '') -ne $Mark) {
            throw "$folder was not made by this tool (no plain $Mark in it that says so): choose another -Name"
        }
    }
    else {
        New-Item -ItemType Directory $folder | Out-Null
        $stream = [IO.File]::Open($markPath, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
        try { $bytes = [Text.Encoding]::ASCII.GetBytes($Mark); $stream.Write($bytes, 0, $bytes.Length) } finally { $stream.Dispose() }
    }
    if ((Split-Path (Resolve-Path -LiteralPath $folder).Path) -ne $online) { throw "The run's folder $folder is not in $online" }
    $lockPath = Join-Path $folder '.lock'
    $lockItem = Get-Item -LiteralPath $lockPath -Force -ErrorAction SilentlyContinue
    if ($lockItem -and -not (Test-PlainItem $lockItem)) { throw "$lockPath is not a plain file: look at it" }
    try { $script:RunLock = [IO.File]::Open($lockPath, [IO.FileMode]::OpenOrCreate, [IO.FileAccess]::ReadWrite, [IO.FileShare]::None) }
    catch { throw "$folder is in use by another run (its .lock is held): wait for it, or choose another -Name" }
    $old = @(Get-ChildItem -LiteralPath $folder -File -Force | Where-Object { $_.Name -ne $Mark -and $_.Name -ne '.lock' -and (-not $Files -or $Files -contains $_.Name) })
    $old | Remove-Item -Force -ErrorAction Stop
    $left = @($old | Where-Object { Test-Path -LiteralPath $_.FullName })
    if ($left) { throw "Could not take away $($left.Name -join ', ') in $folder" }
    return $folder
}

if (-not ('BSOnline.RunJob' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;
namespace BSOnline
{
    public static class RunJob
    {
        [StructLayout(LayoutKind.Sequential)]
        struct BasicLimit
        {
            public long PerProcessUserTimeLimit;
            public long PerJobUserTimeLimit;
            public uint LimitFlags;
            public UIntPtr MinimumWorkingSetSize;
            public UIntPtr MaximumWorkingSetSize;
            public uint ActiveProcessLimit;
            public UIntPtr Affinity;
            public uint PriorityClass;
            public uint SchedulingClass;
        }
        [StructLayout(LayoutKind.Sequential)]
        struct IoCounters
        {
            public ulong ReadOperations, WriteOperations, OtherOperations, ReadBytes, WriteBytes, OtherBytes;
        }
        [StructLayout(LayoutKind.Sequential)]
        struct ExtendedLimit
        {
            public BasicLimit Basic;
            public IoCounters Io;
            public UIntPtr ProcessMemoryLimit;
            public UIntPtr JobMemoryLimit;
            public UIntPtr PeakProcessMemoryUsed;
            public UIntPtr PeakJobMemoryUsed;
        }
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern IntPtr CreateJobObject(IntPtr Attributes, string Name);
        [DllImport("kernel32.dll", SetLastError = true)]
        static extern bool SetInformationJobObject(IntPtr Job, int InfoClass, ref ExtendedLimit Info, uint Length);
        [DllImport("kernel32.dll", SetLastError = true)]
        static extern bool AssignProcessToJobObject(IntPtr Job, IntPtr Process);
        [DllImport("kernel32.dll", SetLastError = true)]
        static extern bool IsProcessInJob(IntPtr Process, IntPtr Job, out bool Result);
        [DllImport("kernel32.dll")]
        static extern IntPtr GetCurrentProcess();
        [DllImport("kernel32.dll", SetLastError = true)]
        static extern bool CloseHandle(IntPtr Handle);
        const uint KillOnJobClose = 0x2000;
        const int ExtendedLimitInformation = 9;
        // Never closed here, and not inherited by the programs: Windows closes it when this process ends, and then
        // ends every program in the job.
        static IntPtr Job = IntPtr.Zero;
        // This process goes into the job (once): every program it starts afterwards is in it from its start.
        public static void AddSelf()
        {
            if (Job != IntPtr.Zero) { return; }
            IntPtr Made = CreateJobObject(IntPtr.Zero, null);
            if (Made == IntPtr.Zero) { throw new Win32Exception(); }
            ExtendedLimit Info = new ExtendedLimit();
            Info.Basic.LimitFlags = KillOnJobClose;
            // (A job not made whole is closed again: this process is not in it.)
            if (!SetInformationJobObject(Made, ExtendedLimitInformation, ref Info, (uint)Marshal.SizeOf(typeof(ExtendedLimit)))
                || !AssignProcessToJobObject(Made, GetCurrentProcess()))
            {
                Win32Exception Failed = new Win32Exception();
                CloseHandle(Made);
                throw Failed;
            }
            Job = Made;
        }
        public static bool Holds(IntPtr Process)
        {
            bool Result;
            if (Job == IntPtr.Zero || !IsProcessInJob(Process, Job, out Result)) { return false; }
            return Result;
        }
    }
}
'@
}

function Test-OwnProgram([string]$Test) {
    if (-not $Test) { return $false }
    $words = [Environment]::GetCommandLineArgs()
    for ($i = 1; $i -lt $words.Count; $i++) {
        $word = $words[$i]
        if ($word -match '^(-|--|/)noe(x(i(t)?)?)?(:.*)?$') { return $false }
        if ($word -match '^(-|--|/)f(i(le?)?)?$') {
            if ($i + 1 -ge $words.Count) { return $false }
            try { $named = [IO.Path]::GetFullPath($words[$i + 1]) } catch { return $false }
            return $named -ieq [IO.Path]::GetFullPath($Test)
        }
    }
    return $false
}
$runner = $MyInvocation.PSCommandPath
if (-not (Test-OwnProgram $runner)) {
    $runnerName = if ($runner) { [IO.Path]::GetFileName($runner) } else { '<test>.ps1' }
    throw "Run the test as a program of its own (pwsh -File Tools/Online/$runnerName ...): from an open shell, the shell would go into the test's job"
}
[BSOnline.RunJob]::AddSelf()

function Add-RunProgram($Process, [string]$What) {
    if (-not [BSOnline.RunJob]::Holds($Process.Handle)) {
        Stop-Process -Id $Process.Id -Force -ErrorAction SilentlyContinue
        throw "$What (process $($Process.Id)) is not in this test's job"
    }
    return $Process
}
