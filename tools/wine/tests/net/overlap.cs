// overlap.cs: reading and writing that goes on in the background, with the thread pool told when it is done (nisse-wine-mono, N-927t). Answers of Windows: overlap.windows
// SPDX-License-Identifier: GPL-2.0-or-later
// REF: -unsafe
using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading;
using Microsoft.Win32.SafeHandles;

static unsafe class Program
{
    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)] static extern SafeFileHandle CreateFileW(string name, uint access, uint share, IntPtr sec, uint how, uint flags, IntPtr template);
    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)] static extern SafeFileHandle CreateNamedPipeW(string name, uint mode, uint kind, uint max, uint outSize, uint inSize, uint timeout, IntPtr sec);
    [DllImport("kernel32", SetLastError = true)] static extern bool ReadFile(SafeFileHandle h, byte* to, int size, IntPtr got, NativeOverlapped* o);
    [DllImport("kernel32", SetLastError = true)] static extern bool WriteFile(SafeFileHandle h, byte* from, int size, out int did, IntPtr o);
    [DllImport("kernel32", SetLastError = true)] static extern bool CancelIoEx(SafeFileHandle h, NativeOverlapped* o);

    static void Try(string what, Func<object> f)
    {
        string said;
        try { said = Convert.ToString(f() ?? "null", System.Globalization.CultureInfo.InvariantCulture); } catch (Exception e) { said = e.GetType().Name + " " + e.HResult.ToString("x8"); }
        Console.WriteLine("  " + what + ": " + said);
    }
    class Result : IAsyncResult { public object AsyncState { get { return "state"; } } public WaitHandle AsyncWaitHandle { get { return null; } } public bool CompletedSynchronously { get { return false; } } public bool IsCompleted { get { return false; } } }

    static string told; static readonly AutoResetEvent done = new AutoResetEvent(false); static Overlapped was; static bool same, pool, background;
    static void Done(uint error, uint bytes, NativeOverlapped* p)
    {
        var o = Overlapped.Unpack(p); same = ReferenceEquals(o, was); pool = Thread.CurrentThread.IsThreadPoolThread; background = Thread.CurrentThread.IsBackground;
        told = "error " + error + ", bytes " + bytes + ", the same object " + same + ", its state " + (o.AsyncResult == null ? "none" : o.AsyncResult.AsyncState); Overlapped.Free(p); done.Set();
    }
    static NativeOverlapped* Pack(int at, object keep) { was = new Overlapped(at, 0, IntPtr.Zero, new Result()); return was.Pack(Done, keep); }
    static string Wait() { return done.WaitOne(5000) ? told : "nothing came"; }

    static void Main()
    {
        Console.WriteLine("packed");
        Try("back again", () => { var o = new Overlapped(); var p = o.Pack(null, null); bool r = ReferenceEquals(Overlapped.Unpack(p), o); Overlapped.Free(p); return r; });
        Try("twice", () => { var o = new Overlapped(); var p = o.Pack(null, null); try { o.Pack(null, null); return "allowed"; } finally { Overlapped.Free(p); } });
        Try("again after free", () => { var o = new Overlapped(); Overlapped.Free(o.Pack(null, null)); var p = o.UnsafePack(null, null); Overlapped.Free(p); return "fine"; });
        Try("numbers", () => { var o = new Overlapped(5, 6, (IntPtr)77, null); var p = o.Pack(null, null); var s = p->OffsetLow + " " + p->OffsetHigh + " " + p->EventHandle + " " + p->InternalLow + " " + p->InternalHigh; Overlapped.Free(p); return s; });
        Try("changed later", () => { var o = new Overlapped(); var p = o.Pack(null, null); o.OffsetLow = 9; o.EventHandleIntPtr = (IntPtr)33; var s = p->OffsetLow + " " + p->EventHandle; p->OffsetHigh = 4; s += " " + o.OffsetHigh; Overlapped.Free(p); return s; });
        Try("a buffer stays", () => { var b = new byte[100]; var o = new Overlapped(); var p = o.Pack(null, b); var a = Marshal.UnsafeAddrOfPinnedArrayElement(b, 0); for (int i = 0; i < 20000; i++) GC.KeepAlive(new byte[200]); GC.Collect(); bool r = a == Marshal.UnsafeAddrOfPinnedArrayElement(b, 0); Overlapped.Free(p); return r; });
        Try("two buffers", () => { var o = new Overlapped(); var p = o.Pack(null, new object[] { new byte[3], new int[2] }); Overlapped.Free(p); return "fine"; });
        Try("one that cannot stay", () => { var p = new Overlapped().Pack(null, new string[] { "a" }); Overlapped.Free(p); return "fine"; });
        Try("free nothing", () => { Overlapped.Free(null); return "fine"; });
        Try("unpack nothing", () => Overlapped.Unpack(null));

        Console.WriteLine("queued");
        Try("by hand", () => { var r = ThreadPool.UnsafeQueueNativeOverlapped(Pack(0, null)); return r + ", " + Wait() + ", in the pool " + pool + ", background " + background; });
        Try("a hundred", () => { int n = 0; var all = new CountdownEvent(100); for (int i = 0; i < 100; i++) ThreadPool.UnsafeQueueNativeOverlapped(new Overlapped().Pack((e, b, p) => { Interlocked.Increment(ref n); Overlapped.Free(p); all.Signal(); }, null)); all.Wait(5000); return n; });

        string name = Path.GetTempFileName(); File.WriteAllText(name, "0123456789");
        Console.WriteLine("a file");
        var h = CreateFileW(name, 0x80000000, 3, IntPtr.Zero, 3, 0x40000000, IntPtr.Zero);
        Try("bind", () => ThreadPool.BindHandle(h));
        Try("bind again", () => ThreadPool.BindHandle(h));
        Try("bind nothing", () => ThreadPool.BindHandle((SafeHandle)null));
        Try("bind a wrong one", () => ThreadPool.BindHandle(new SafeFileHandle((IntPtr)0x7ffffff0, false)));
        var buffer = new byte[4];
        Try("read", () => { fixed (byte* b = buffer) { if (!ReadFile(h, b, 4, IntPtr.Zero, Pack(3, buffer)) && Marshal.GetLastWin32Error() != 997) return "failed " + Marshal.GetLastWin32Error(); return Wait() + ", " + System.Text.Encoding.ASCII.GetString(buffer); } });
        Try("read a little", () => { fixed (byte* b = buffer) { ReadFile(h, b, 4, IntPtr.Zero, Pack(8, buffer)); return Wait(); } });
        h.Close(); File.Delete(name);

        Console.WriteLine("a pipe");
        string pipe = @"\\.\pipe\nisse-overlap-" + System.Diagnostics.Process.GetCurrentProcess().Id;
        var server = CreateNamedPipeW(pipe, 0x40000003, 0, 1, 4096, 4096, 0, IntPtr.Zero); var client = CreateFileW(pipe, 0xC0000000, 0, IntPtr.Zero, 3, 0, IntPtr.Zero);
        Try("there", () => !server.IsInvalid && !client.IsInvalid && ThreadPool.BindHandle(server));
        Try("read before it is written", () => { fixed (byte* b = buffer) { bool now = ReadFile(server, b, 4, IntPtr.Zero, Pack(0, buffer)); int e = Marshal.GetLastWin32Error(); bool early = done.WaitOne(100); int did; fixed (byte* w = new byte[] { 65, 66, 67 }) WriteFile(client, w, 3, out did, IntPtr.Zero); return now + " " + e + ", too early " + early + ", " + Wait() + ", " + (char)buffer[0]; } });
        Try("read after it is written", () => { fixed (byte* b = buffer) { int did; fixed (byte* w = new byte[] { 68, 69, 70 }) WriteFile(client, w, 3, out did, IntPtr.Zero); bool now = ReadFile(server, b, 4, IntPtr.Zero, Pack(0, buffer)); return now + ", " + Wait() + ", " + (char)buffer[0]; } });
        Try("a part of it, then the rest", () => { fixed (byte* b = buffer) { int did; fixed (byte* w = new byte[] { 71, 72, 73, 74, 75, 76 }) WriteFile(client, w, 6, out did, IntPtr.Zero); ReadFile(server, b, 4, IntPtr.Zero, Pack(0, buffer)); var one = Wait() + ", " + (char)buffer[0]; ReadFile(server, b, 4, IntPtr.Zero, Pack(0, buffer)); return one + "; " + Wait() + ", " + (char)buffer[0]; } });
        Try("canceled", () => { fixed (byte* b = buffer) { var p = Pack(0, buffer); ReadFile(server, b, 4, IntPtr.Zero, p); CancelIoEx(server, p); return Wait(); } });
        Try("the other side is gone", () => { fixed (byte* b = buffer) { ReadFile(server, b, 4, IntPtr.Zero, Pack(0, buffer)); client.Close(); return Wait(); } });
        server.Close();

        Console.WriteLine("a pipe of messages");
        server = CreateNamedPipeW(pipe, 0x40000003, 6, 1, 4096, 4096, 0, IntPtr.Zero); client = CreateFileW(pipe, 0xC0000000, 0, IntPtr.Zero, 3, 0, IntPtr.Zero);
        Try("there", () => !server.IsInvalid && !client.IsInvalid && ThreadPool.BindHandle(server));
        Try("a part of it, then the rest", () => { fixed (byte* b = buffer) { int did; fixed (byte* w = new byte[] { 71, 72, 73, 74, 75, 76 }) WriteFile(client, w, 6, out did, IntPtr.Zero); bool now = ReadFile(server, b, 4, IntPtr.Zero, Pack(0, buffer)); int e = Marshal.GetLastWin32Error(); var one = (now || e == 997 || e == 234) + ", " + Wait() + ", " + (char)buffer[0]; ReadFile(server, b, 4, IntPtr.Zero, Pack(0, buffer)); return one + "; " + Wait() + ", " + (char)buffer[0]; } });
        Try("a part of it, waited for", () => { fixed (byte* b = buffer) { int did; bool now = ReadFile(server, b, 4, IntPtr.Zero, Pack(0, buffer)); int e = Marshal.GetLastWin32Error(); fixed (byte* w = new byte[] { 77, 72, 73, 74, 75, 76 }) WriteFile(client, w, 6, out did, IntPtr.Zero); return (now || e == 997 || e == 234) + ", " + Wait() + ", " + (char)buffer[0]; } });
        Try("one that waits for another", () => { fixed (byte* b = buffer) fixed (byte* w = new byte[] { 78, 72 }) { int did; var second = new ManualResetEvent(false); string heard = "nothing"; var end = new ManualResetEvent(false);
            NativeOverlapped* one = new Overlapped().Pack((e, n, p) => { Overlapped.Free(p); heard = second.WaitOne(5000) ? "the other came" : "it never came"; end.Set(); }, buffer), two = new Overlapped().Pack((e, n, p) => { Overlapped.Free(p); second.Set(); }, buffer);
            WriteFile(client, w, 2, out did, IntPtr.Zero); WriteFile(client, w, 2, out did, IntPtr.Zero); ReadFile(server, b, 4, IntPtr.Zero, one); ReadFile(server, b, 4, IntPtr.Zero, two); end.WaitOne(8000); return heard; } });
        client.Close(); server.Close();
    }
}
