using System;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using Microsoft.Win32.SafeHandles;

namespace UEgame.Validation
{
    // Windows host only. Membership is fixed before the first instruction in the child.
    public sealed class ProcessGroup : IDisposable
    {
        private readonly SafeFileHandle job;
        private readonly SafeFileHandle process;
        public int Id { get; }
        public DateTime StartedUtc { get; }

        private ProcessGroup(SafeFileHandle job, SafeFileHandle process, int id)
        {
            this.job = job;
            this.process = process;
            Id = id;
            Check(GetProcessTimes(process, out long created, out _, out _, out _));
            StartedUtc = DateTime.FromFileTimeUtc(created);
        }

        // CommandLineToArgvW / Microsoft CRT quoting. The executable path is passed separately.
        private static string Quote(string value)
        {
            if (value.IndexOf('\0') >= 0) throw new ArgumentException("NUL in process argument.");
            if (value.Length > 0 && !value.Any(c => char.IsWhiteSpace(c) || c == '"')) return value;
            var quoted = new StringBuilder().Append('"');
            int slashes = 0;
            foreach (char c in value)
            {
                if (c == '\\') { ++slashes; continue; }
                quoted.Append('\\', c == '"' ? 2 * slashes + 1 : slashes).Append(c);
                slashes = 0;
            }
            return quoted.Append('\\', slashes * 2).Append('"').ToString();
        }

        public static ProcessGroup Start(string program, string[] args, string cwd, string stdout, string stderr)
        {
            var command = new StringBuilder(string.Join(" ", new[] { program }.Concat(args).Select(Quote)));
            using (var input = new FileStream("NUL", FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Inheritable))
            using (var output = new FileStream(stdout, FileMode.CreateNew, FileAccess.Write, FileShare.Read | FileShare.Inheritable))
            using (var error = new FileStream(stderr, FileMode.CreateNew, FileAccess.Write, FileShare.Read | FileShare.Inheritable))
            {
                var group = CreateJobObject(IntPtr.Zero, null);
                if (group.IsInvalid) throw new Win32Exception();
                SafeFileHandle target = null;
                IntPtr attributes = IntPtr.Zero, handleList = IntPtr.Zero;
                bool initialized = false;
                try
                {
                    var limits = new ExtendedLimits();
                    limits.Basic.LimitFlags = 0x2000; // JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE
                    Check(SetInformationJobObject(group, 9, ref limits, Marshal.SizeOf<ExtendedLimits>()));
                    IntPtr size = IntPtr.Zero;
                    InitializeProcThreadAttributeList(IntPtr.Zero, 1, 0, ref size);
                    attributes = Marshal.AllocHGlobal(size);
                    Check(InitializeProcThreadAttributeList(attributes, 1, 0, ref size));
                    initialized = true;
                    var handles = new[] { input.SafeFileHandle.DangerousGetHandle(), output.SafeFileHandle.DangerousGetHandle(), error.SafeFileHandle.DangerousGetHandle() };
                    handleList = Marshal.AllocHGlobal(IntPtr.Size * handles.Length);
                    Marshal.Copy(handles, 0, handleList, handles.Length);
                    Check(UpdateProcThreadAttribute(attributes, 0, (IntPtr)0x20002, handleList, (IntPtr)(IntPtr.Size * handles.Length), IntPtr.Zero, IntPtr.Zero));
                    var start = new StartupInfo();
                    start.Size = Marshal.SizeOf<StartupInfo>();
                    start.Flags = 0x100; // STARTF_USESTDHANDLES
                    start.Input = handles[0]; start.Output = handles[1]; start.Error = handles[2];
                    start.Attributes = attributes;
                    // CREATE_SUSPENDED | CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT
                    Check(CreateProcess(program, command, IntPtr.Zero, IntPtr.Zero, true, 0x08080004, IntPtr.Zero, cwd, ref start, out var info));
                    target = new SafeFileHandle(info.Process, true);
                    using (var thread = new SafeFileHandle(info.Thread, true))
                    {
                        Check(AssignProcessToJobObject(group, target));
                        var result = new ProcessGroup(group, target, info.Id);
                        if (ResumeThread(thread) == uint.MaxValue) throw new Win32Exception();
                        return result;
                    }
                } catch {
                    if (target != null) { TerminateProcess(target, 1); WaitForSingleObject(target, 5000); target.Dispose(); }
                    group.Dispose();
                    throw;
                } finally {
                    if (initialized) DeleteProcThreadAttributeList(attributes);
                    Marshal.FreeHGlobal(attributes);
                    Marshal.FreeHGlobal(handleList);
                }
            }
        }

        public bool Exited => WaitForSingleObject(process, 0) == 0;
        public int ExitCode { get { Check(GetExitCodeProcess(process, out int code)); return code; } }
        public bool WaitUntilEmpty(int milliseconds)
        {
            var time = Stopwatch.StartNew();
            while (true)
            {
                Check(QueryInformationJobObject(job, 1, out Accounting accounting, Marshal.SizeOf<Accounting>(), IntPtr.Zero));
                if (accounting.ActiveProcesses == 0 && Exited) return true;
                int remaining = milliseconds - (int)time.ElapsedMilliseconds;
                if (remaining <= 0) return false;
                Thread.Sleep(Math.Min(remaining, 25));
            }
        }
        public void Terminate() { Check(TerminateJobObject(job, 1)); }
        public void Dispose() { job.Dispose(); process.Dispose(); }
        private static void Check(bool ok) { if (!ok) throw new Win32Exception(Marshal.GetLastWin32Error()); }

        [StructLayout(LayoutKind.Sequential)] private struct StartupInfo {
            public int Size; public IntPtr Reserved, Desktop, Title; public int X,Y,XSize,YSize,XChars,YChars,Fill,Flags;
            public short Show, ReservedSize; public IntPtr Reserved2,Input,Output,Error,Attributes;
        }
        [StructLayout(LayoutKind.Sequential)] private struct CreatedProcess { public IntPtr Process,Thread; public int Id,ThreadId; }
        [StructLayout(LayoutKind.Sequential)] private struct BasicLimits {
            public long ProcessUser,JobUser; public uint LimitFlags; public UIntPtr MinSet,MaxSet;
            public uint Active; public UIntPtr Affinity; public uint Priority,Scheduling;
        }
        [StructLayout(LayoutKind.Sequential)] private struct ExtendedLimits {
            public BasicLimits Basic; public ulong ReadOps,WriteOps,OtherOps,ReadBytes,WriteBytes,OtherBytes;
            public UIntPtr ProcessMem,JobMem,PeakProcess,PeakJob;
        }
        [StructLayout(LayoutKind.Sequential)] private struct Accounting {
            public long User,Kernel,PeriodUser,PeriodKernel; public uint Faults,Total,ActiveProcesses,Terminated;
        }
        [DllImport("kernel32", SetLastError=true, CharSet=CharSet.Unicode)] private static extern SafeFileHandle CreateJobObject(IntPtr sa, string name);
        [DllImport("kernel32", SetLastError=true)] private static extern bool SetInformationJobObject(SafeFileHandle job, int type, ref ExtendedLimits limits, int size);
        [DllImport("kernel32", SetLastError=true)] private static extern bool QueryInformationJobObject(SafeFileHandle job, int type, out Accounting data, int size, IntPtr returned);
        [DllImport("kernel32", SetLastError=true)] private static extern bool AssignProcessToJobObject(SafeFileHandle job, SafeFileHandle process);
        [DllImport("kernel32", SetLastError=true)] private static extern bool TerminateJobObject(SafeFileHandle job, uint code);
        [DllImport("kernel32", SetLastError=true)] private static extern bool TerminateProcess(SafeFileHandle process, uint code);
        [DllImport("kernel32", SetLastError=true)] private static extern uint ResumeThread(SafeFileHandle thread);
        [DllImport("kernel32", SetLastError=true)] private static extern uint WaitForSingleObject(SafeFileHandle handle, uint timeout);
        [DllImport("kernel32", SetLastError=true)] private static extern bool GetExitCodeProcess(SafeFileHandle process, out int code);
        [DllImport("kernel32", SetLastError=true)] private static extern bool GetProcessTimes(SafeFileHandle process, out long created, out long exited, out long kernel, out long user);
        [DllImport("kernel32", SetLastError=true)] private static extern bool InitializeProcThreadAttributeList(IntPtr list, int count, uint flags, ref IntPtr size);
        [DllImport("kernel32", SetLastError=true)] private static extern bool UpdateProcThreadAttribute(IntPtr list, uint flags, IntPtr attribute, IntPtr value, IntPtr size, IntPtr previous, IntPtr returned);
        [DllImport("kernel32")] private static extern void DeleteProcThreadAttributeList(IntPtr list);
        [DllImport("kernel32", SetLastError=true, CharSet=CharSet.Unicode)] private static extern bool CreateProcess(string app, StringBuilder command, IntPtr procAttr, IntPtr threadAttr, bool inherit, uint flags, IntPtr env, string cwd, ref StartupInfo si, out CreatedProcess pi);
    }
}
