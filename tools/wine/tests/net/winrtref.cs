// SPDX-License-Identifier: GPL-2.0-or-later
// winrtref.cs: do the Windows Runtime types that a .NET program refers to exist, and can it wait for their work? (nisse's own test) build.sh builds it on Windows, whose compiler marks the
// references the way real programs have them.
using System;
using System.IO;
using System.Runtime.CompilerServices;
using System.Threading.Tasks;

static class P
{
    static int bad;
    static void Say(string what, bool ok) { Console.WriteLine((ok ? "ok   " : "FAIL ") + what); if (!ok) bad++; }
    // each in a function of its own, because a type that is missing stops the whole function it is in
    static void Try(string what, Func<bool> f) { try { Say(what, f()); } catch (Exception e) { Say(what + ": " + e.GetType().Name, false); } }
    [MethodImpl(MethodImplOptions.NoInlining)]
    static bool Struct() { var s = new Windows.Graphics.SizeInt32(); s.Width = 3; s.Height = 4; return s.Width * s.Height == 12; }
    [MethodImpl(MethodImplOptions.NoInlining)]
    static bool Enum() { return (int)Windows.Foundation.AsyncStatus.Error == 3 && Windows.Graphics.DirectX.DirectXPixelFormat.B8G8R8A8UIntNormalized.ToString() == "B8G8R8A8UIntNormalized"; }
    [MethodImpl(MethodImplOptions.NoInlining)]
    static bool Delegate() { int n = 0; Windows.Foundation.TypedEventHandler<string, int> h = (s, i) => n = i; h("", 5); return n == 5; }
    [MethodImpl(MethodImplOptions.NoInlining)]
    static bool Generic() { return typeof(Windows.Foundation.IAsyncOperation<Windows.Storage.StorageFile>).GetInterface("Windows.Foundation.IAsyncInfo") != null; }
    // a program that is not from a Windows package has no Package.Current, and programs find out that way
    [MethodImpl(MethodImplOptions.NoInlining)]
    static bool NoPackage() { try { return Windows.ApplicationModel.Package.Current == null; } catch (InvalidOperationException) { return true; } }
    const string Here = @"C:\Windows\win.ini", Gone = @"C:\Windows\no such file.ini";
    static async Task<string> Open(string path) { return (await Windows.Storage.StorageFile.GetFileFromPathAsync(path)).Path; }
    [MethodImpl(MethodImplOptions.NoInlining)]
    static bool Await() { return Open(Here).Result.Equals(Here, StringComparison.OrdinalIgnoreCase); }
    [MethodImpl(MethodImplOptions.NoInlining)]
    static bool AwaitFails() { try { return Open(Gone).Result == null; } catch (AggregateException e) { return e.InnerException is FileNotFoundException; } }
    [MethodImpl(MethodImplOptions.NoInlining)]
    static bool AsTask() { var t = Windows.Storage.StorageFile.GetFileFromPathAsync(Here).AsTask(); t.Wait(); return t.Result.Name.Equals("win.ini", StringComparison.OrdinalIgnoreCase); }
    [MethodImpl(MethodImplOptions.NoInlining)]
    static bool NoQueue() { return Windows.System.DispatcherQueue.GetForCurrentThread() == null; }

    static int Main()
    {
        Try("a struct", Struct); Try("enums", Enum); Try("a delegate", Delegate); Try("a generic interface", Generic); Try("no package", NoPackage);
        Try("await", Await); Try("await something that fails", AwaitFails); Try("as a task", AsTask); Try("no queue", NoQueue);
        Console.WriteLine(bad == 0 ? "PASS" : "FAILED " + bad);
        return bad;
    }
}
