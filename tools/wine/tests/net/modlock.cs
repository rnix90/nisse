// SPDX-License-Identifier: GPL-2.0-or-later
// modlock.cs: calls into Windows whose signature has a "custom modifier" (here from "in"; C++/CLI programs are full of them) while another thread uses a COM object through
// interfaces it has not used before.
// Mono compared such signatures with its inner lock held and loaded the modifier's type for it, which takes the outer lock; the other thread holds the outer and wants the inner one: both stood
// still for good (nisse's own test; seen in Affinity, once in a while at the start). Run it several times.
using System;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Threading;

static unsafe class P
{
    [DllImport("kernel32.dll", CharSet = CharSet.Ansi)] static extern IntPtr GetProcAddress(IntPtr module, string name);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern IntPtr GetModuleHandle(string name);
    [DllImport("kernel32.dll")] static extern void ExitProcess(uint code);
    // both threads begin every step together, or one of them a little later: how much later is different in every step
    static int here, step;
    public static void Together(int wait) { int now = Volatile.Read(ref step); if (Interlocked.Increment(ref here) == 2) { here = 0; Volatile.Write(ref step, now + 1); } else while (Volatile.Read(ref step) == now) { } Thread.SpinWait(wait); }

    static int Main()
    {
        // ignores what it is given (64 bit only)
        Calls.f = (delegate* unmanaged[Cdecl]<in int, in long, uint>)GetProcAddress(GetModuleHandle("kernel32.dll"), "GetCurrentProcessId");
        uint me = (uint)System.Diagnostics.Process.GetCurrentProcess().Id; bool right = true;
        // a program that stands still cannot even say so any more, so this one is ready before
        Marshal.Prelink(typeof(P).GetMethod("ExitProcess", System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Static));
        Console.WriteLine("if this is the last line, it stands still");
        var one = new Thread(() => right = Calls.All() == me * (ulong)Calls.Count);
        var two = new Thread(Types.Load);
        one.IsBackground = two.IsBackground = true;
        one.Start(); two.Start();
        if (!one.Join(20000) || !two.Join(20000)) ExitProcess(1);
        Console.WriteLine(right ? "PASS" : "FAILED: wrong answers");
        return right ? 0 : 1;
    }
}
static unsafe class Calls
{
    public static delegate* unmanaged[Cdecl]<in int, in long, uint> f;
    static int a = 1; static long b = 2;
    public const int Count = 300;
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C0() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C1() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C2() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C3() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C4() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C5() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C6() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C7() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C8() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C9() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C10() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C11() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C12() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C13() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C14() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C15() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C16() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C17() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C18() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C19() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C20() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C21() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C22() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C23() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C24() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C25() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C26() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C27() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C28() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C29() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C30() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C31() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C32() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C33() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C34() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C35() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C36() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C37() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C38() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C39() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C40() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C41() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C42() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C43() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C44() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C45() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C46() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C47() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C48() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C49() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C50() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C51() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C52() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C53() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C54() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C55() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C56() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C57() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C58() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C59() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C60() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C61() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C62() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C63() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C64() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C65() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C66() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C67() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C68() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C69() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C70() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C71() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C72() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C73() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C74() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C75() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C76() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C77() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C78() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C79() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C80() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C81() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C82() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C83() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C84() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C85() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C86() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C87() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C88() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C89() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C90() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C91() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C92() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C93() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C94() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C95() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C96() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C97() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C98() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C99() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C100() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C101() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C102() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C103() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C104() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C105() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C106() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C107() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C108() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C109() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C110() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C111() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C112() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C113() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C114() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C115() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C116() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C117() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C118() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C119() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C120() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C121() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C122() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C123() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C124() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C125() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C126() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C127() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C128() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C129() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C130() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C131() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C132() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C133() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C134() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C135() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C136() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C137() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C138() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C139() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C140() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C141() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C142() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C143() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C144() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C145() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C146() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C147() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C148() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C149() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C150() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C151() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C152() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C153() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C154() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C155() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C156() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C157() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C158() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C159() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C160() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C161() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C162() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C163() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C164() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C165() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C166() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C167() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C168() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C169() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C170() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C171() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C172() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C173() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C174() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C175() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C176() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C177() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C178() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C179() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C180() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C181() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C182() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C183() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C184() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C185() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C186() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C187() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C188() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C189() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C190() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C191() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C192() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C193() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C194() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C195() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C196() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C197() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C198() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C199() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C200() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C201() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C202() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C203() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C204() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C205() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C206() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C207() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C208() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C209() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C210() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C211() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C212() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C213() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C214() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C215() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C216() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C217() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C218() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C219() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C220() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C221() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C222() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C223() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C224() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C225() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C226() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C227() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C228() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C229() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C230() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C231() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C232() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C233() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C234() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C235() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C236() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C237() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C238() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C239() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C240() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C241() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C242() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C243() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C244() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C245() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C246() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C247() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C248() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C249() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C250() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C251() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C252() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C253() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C254() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C255() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C256() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C257() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C258() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C259() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C260() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C261() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C262() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C263() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C264() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C265() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C266() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C267() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C268() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C269() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C270() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C271() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C272() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C273() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C274() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C275() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C276() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C277() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C278() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C279() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C280() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C281() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C282() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C283() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C284() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C285() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C286() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C287() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C288() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C289() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C290() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C291() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C292() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C293() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C294() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C295() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C296() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C297() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C298() { return f(in a, in b); }
    [MethodImpl(MethodImplOptions.NoInlining)] static uint C299() { return f(in a, in b); }
    public static ulong All()
    {
        ulong n = 0;
        P.Together(0); n += C0();
        P.Together(0); n += C1();
        P.Together(0); n += C2();
        P.Together(0); n += C3();
        P.Together(20); n += C4();
        P.Together(0); n += C5();
        P.Together(0); n += C6();
        P.Together(0); n += C7();
        P.Together(40); n += C8();
        P.Together(0); n += C9();
        P.Together(0); n += C10();
        P.Together(0); n += C11();
        P.Together(60); n += C12();
        P.Together(0); n += C13();
        P.Together(0); n += C14();
        P.Together(0); n += C15();
        P.Together(80); n += C16();
        P.Together(0); n += C17();
        P.Together(0); n += C18();
        P.Together(0); n += C19();
        P.Together(100); n += C20();
        P.Together(0); n += C21();
        P.Together(0); n += C22();
        P.Together(0); n += C23();
        P.Together(120); n += C24();
        P.Together(0); n += C25();
        P.Together(0); n += C26();
        P.Together(0); n += C27();
        P.Together(140); n += C28();
        P.Together(0); n += C29();
        P.Together(0); n += C30();
        P.Together(0); n += C31();
        P.Together(160); n += C32();
        P.Together(0); n += C33();
        P.Together(0); n += C34();
        P.Together(0); n += C35();
        P.Together(180); n += C36();
        P.Together(0); n += C37();
        P.Together(0); n += C38();
        P.Together(0); n += C39();
        P.Together(200); n += C40();
        P.Together(0); n += C41();
        P.Together(0); n += C42();
        P.Together(0); n += C43();
        P.Together(220); n += C44();
        P.Together(0); n += C45();
        P.Together(0); n += C46();
        P.Together(0); n += C47();
        P.Together(240); n += C48();
        P.Together(0); n += C49();
        P.Together(0); n += C50();
        P.Together(0); n += C51();
        P.Together(260); n += C52();
        P.Together(0); n += C53();
        P.Together(0); n += C54();
        P.Together(0); n += C55();
        P.Together(280); n += C56();
        P.Together(0); n += C57();
        P.Together(0); n += C58();
        P.Together(0); n += C59();
        P.Together(300); n += C60();
        P.Together(0); n += C61();
        P.Together(0); n += C62();
        P.Together(0); n += C63();
        P.Together(320); n += C64();
        P.Together(0); n += C65();
        P.Together(0); n += C66();
        P.Together(0); n += C67();
        P.Together(340); n += C68();
        P.Together(0); n += C69();
        P.Together(0); n += C70();
        P.Together(0); n += C71();
        P.Together(360); n += C72();
        P.Together(0); n += C73();
        P.Together(0); n += C74();
        P.Together(0); n += C75();
        P.Together(380); n += C76();
        P.Together(0); n += C77();
        P.Together(0); n += C78();
        P.Together(0); n += C79();
        P.Together(400); n += C80();
        P.Together(0); n += C81();
        P.Together(0); n += C82();
        P.Together(0); n += C83();
        P.Together(420); n += C84();
        P.Together(0); n += C85();
        P.Together(0); n += C86();
        P.Together(0); n += C87();
        P.Together(440); n += C88();
        P.Together(0); n += C89();
        P.Together(0); n += C90();
        P.Together(0); n += C91();
        P.Together(460); n += C92();
        P.Together(0); n += C93();
        P.Together(0); n += C94();
        P.Together(0); n += C95();
        P.Together(480); n += C96();
        P.Together(0); n += C97();
        P.Together(0); n += C98();
        P.Together(0); n += C99();
        P.Together(500); n += C100();
        P.Together(0); n += C101();
        P.Together(0); n += C102();
        P.Together(0); n += C103();
        P.Together(520); n += C104();
        P.Together(0); n += C105();
        P.Together(0); n += C106();
        P.Together(0); n += C107();
        P.Together(540); n += C108();
        P.Together(0); n += C109();
        P.Together(0); n += C110();
        P.Together(0); n += C111();
        P.Together(560); n += C112();
        P.Together(0); n += C113();
        P.Together(0); n += C114();
        P.Together(0); n += C115();
        P.Together(580); n += C116();
        P.Together(0); n += C117();
        P.Together(0); n += C118();
        P.Together(0); n += C119();
        P.Together(600); n += C120();
        P.Together(0); n += C121();
        P.Together(0); n += C122();
        P.Together(0); n += C123();
        P.Together(620); n += C124();
        P.Together(0); n += C125();
        P.Together(0); n += C126();
        P.Together(0); n += C127();
        P.Together(640); n += C128();
        P.Together(0); n += C129();
        P.Together(0); n += C130();
        P.Together(0); n += C131();
        P.Together(660); n += C132();
        P.Together(0); n += C133();
        P.Together(0); n += C134();
        P.Together(0); n += C135();
        P.Together(680); n += C136();
        P.Together(0); n += C137();
        P.Together(0); n += C138();
        P.Together(0); n += C139();
        P.Together(700); n += C140();
        P.Together(0); n += C141();
        P.Together(0); n += C142();
        P.Together(0); n += C143();
        P.Together(720); n += C144();
        P.Together(0); n += C145();
        P.Together(0); n += C146();
        P.Together(0); n += C147();
        P.Together(740); n += C148();
        P.Together(0); n += C149();
        P.Together(0); n += C150();
        P.Together(0); n += C151();
        P.Together(760); n += C152();
        P.Together(0); n += C153();
        P.Together(0); n += C154();
        P.Together(0); n += C155();
        P.Together(780); n += C156();
        P.Together(0); n += C157();
        P.Together(0); n += C158();
        P.Together(0); n += C159();
        P.Together(800); n += C160();
        P.Together(0); n += C161();
        P.Together(0); n += C162();
        P.Together(0); n += C163();
        P.Together(820); n += C164();
        P.Together(0); n += C165();
        P.Together(0); n += C166();
        P.Together(0); n += C167();
        P.Together(840); n += C168();
        P.Together(0); n += C169();
        P.Together(0); n += C170();
        P.Together(0); n += C171();
        P.Together(860); n += C172();
        P.Together(0); n += C173();
        P.Together(0); n += C174();
        P.Together(0); n += C175();
        P.Together(880); n += C176();
        P.Together(0); n += C177();
        P.Together(0); n += C178();
        P.Together(0); n += C179();
        P.Together(900); n += C180();
        P.Together(0); n += C181();
        P.Together(0); n += C182();
        P.Together(0); n += C183();
        P.Together(920); n += C184();
        P.Together(0); n += C185();
        P.Together(0); n += C186();
        P.Together(0); n += C187();
        P.Together(940); n += C188();
        P.Together(0); n += C189();
        P.Together(0); n += C190();
        P.Together(0); n += C191();
        P.Together(960); n += C192();
        P.Together(0); n += C193();
        P.Together(0); n += C194();
        P.Together(0); n += C195();
        P.Together(980); n += C196();
        P.Together(0); n += C197();
        P.Together(0); n += C198();
        P.Together(0); n += C199();
        P.Together(1000); n += C200();
        P.Together(0); n += C201();
        P.Together(0); n += C202();
        P.Together(0); n += C203();
        P.Together(1020); n += C204();
        P.Together(0); n += C205();
        P.Together(0); n += C206();
        P.Together(0); n += C207();
        P.Together(1040); n += C208();
        P.Together(0); n += C209();
        P.Together(0); n += C210();
        P.Together(0); n += C211();
        P.Together(1060); n += C212();
        P.Together(0); n += C213();
        P.Together(0); n += C214();
        P.Together(0); n += C215();
        P.Together(1080); n += C216();
        P.Together(0); n += C217();
        P.Together(0); n += C218();
        P.Together(0); n += C219();
        P.Together(1100); n += C220();
        P.Together(0); n += C221();
        P.Together(0); n += C222();
        P.Together(0); n += C223();
        P.Together(1120); n += C224();
        P.Together(0); n += C225();
        P.Together(0); n += C226();
        P.Together(0); n += C227();
        P.Together(1140); n += C228();
        P.Together(0); n += C229();
        P.Together(0); n += C230();
        P.Together(0); n += C231();
        P.Together(1160); n += C232();
        P.Together(0); n += C233();
        P.Together(0); n += C234();
        P.Together(0); n += C235();
        P.Together(1180); n += C236();
        P.Together(0); n += C237();
        P.Together(0); n += C238();
        P.Together(0); n += C239();
        P.Together(1200); n += C240();
        P.Together(0); n += C241();
        P.Together(0); n += C242();
        P.Together(0); n += C243();
        P.Together(1220); n += C244();
        P.Together(0); n += C245();
        P.Together(0); n += C246();
        P.Together(0); n += C247();
        P.Together(1240); n += C248();
        P.Together(0); n += C249();
        P.Together(0); n += C250();
        P.Together(0); n += C251();
        P.Together(1260); n += C252();
        P.Together(0); n += C253();
        P.Together(0); n += C254();
        P.Together(0); n += C255();
        P.Together(1280); n += C256();
        P.Together(0); n += C257();
        P.Together(0); n += C258();
        P.Together(0); n += C259();
        P.Together(1300); n += C260();
        P.Together(0); n += C261();
        P.Together(0); n += C262();
        P.Together(0); n += C263();
        P.Together(1320); n += C264();
        P.Together(0); n += C265();
        P.Together(0); n += C266();
        P.Together(0); n += C267();
        P.Together(1340); n += C268();
        P.Together(0); n += C269();
        P.Together(0); n += C270();
        P.Together(0); n += C271();
        P.Together(1360); n += C272();
        P.Together(0); n += C273();
        P.Together(0); n += C274();
        P.Together(0); n += C275();
        P.Together(1380); n += C276();
        P.Together(0); n += C277();
        P.Together(0); n += C278();
        P.Together(0); n += C279();
        P.Together(1400); n += C280();
        P.Together(0); n += C281();
        P.Together(0); n += C282();
        P.Together(0); n += C283();
        P.Together(1420); n += C284();
        P.Together(0); n += C285();
        P.Together(0); n += C286();
        P.Together(0); n += C287();
        P.Together(1440); n += C288();
        P.Together(0); n += C289();
        P.Together(0); n += C290();
        P.Together(0); n += C291();
        P.Together(1460); n += C292();
        P.Together(0); n += C293();
        P.Together(0); n += C294();
        P.Together(0); n += C295();
        P.Together(1480); n += C296();
        P.Together(0); n += C297();
        P.Together(0); n += C298();
        P.Together(0); n += C299();
        return n;
    }
}
static class Types
{
    [DllImport("ole32.dll")] static extern int CreateBindCtx(uint r, [MarshalAs(UnmanagedType.IUnknown)] out object c);
    [MethodImpl(MethodImplOptions.NoInlining)] static void L0(object o) { ((S0)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L1(object o) { ((S1)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L2(object o) { ((S2)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L3(object o) { ((S3)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L4(object o) { ((S4)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L5(object o) { ((S5)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L6(object o) { ((S6)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L7(object o) { ((S7)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L8(object o) { ((S8)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L9(object o) { ((S9)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L10(object o) { ((S10)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L11(object o) { ((S11)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L12(object o) { ((S12)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L13(object o) { ((S13)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L14(object o) { ((S14)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L15(object o) { ((S15)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L16(object o) { ((S16)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L17(object o) { ((S17)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L18(object o) { ((S18)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L19(object o) { ((S19)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L20(object o) { ((S20)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L21(object o) { ((S21)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L22(object o) { ((S22)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L23(object o) { ((S23)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L24(object o) { ((S24)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L25(object o) { ((S25)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L26(object o) { ((S26)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L27(object o) { ((S27)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L28(object o) { ((S28)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L29(object o) { ((S29)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L30(object o) { ((S30)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L31(object o) { ((S31)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L32(object o) { ((S32)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L33(object o) { ((S33)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L34(object o) { ((S34)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L35(object o) { ((S35)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L36(object o) { ((S36)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L37(object o) { ((S37)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L38(object o) { ((S38)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L39(object o) { ((S39)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L40(object o) { ((S40)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L41(object o) { ((S41)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L42(object o) { ((S42)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L43(object o) { ((S43)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L44(object o) { ((S44)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L45(object o) { ((S45)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L46(object o) { ((S46)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L47(object o) { ((S47)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L48(object o) { ((S48)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L49(object o) { ((S49)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L50(object o) { ((S50)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L51(object o) { ((S51)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L52(object o) { ((S52)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L53(object o) { ((S53)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L54(object o) { ((S54)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L55(object o) { ((S55)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L56(object o) { ((S56)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L57(object o) { ((S57)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L58(object o) { ((S58)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L59(object o) { ((S59)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L60(object o) { ((S60)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L61(object o) { ((S61)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L62(object o) { ((S62)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L63(object o) { ((S63)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L64(object o) { ((S64)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L65(object o) { ((S65)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L66(object o) { ((S66)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L67(object o) { ((S67)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L68(object o) { ((S68)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L69(object o) { ((S69)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L70(object o) { ((S70)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L71(object o) { ((S71)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L72(object o) { ((S72)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L73(object o) { ((S73)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L74(object o) { ((S74)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L75(object o) { ((S75)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L76(object o) { ((S76)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L77(object o) { ((S77)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L78(object o) { ((S78)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L79(object o) { ((S79)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L80(object o) { ((S80)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L81(object o) { ((S81)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L82(object o) { ((S82)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L83(object o) { ((S83)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L84(object o) { ((S84)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L85(object o) { ((S85)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L86(object o) { ((S86)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L87(object o) { ((S87)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L88(object o) { ((S88)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L89(object o) { ((S89)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L90(object o) { ((S90)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L91(object o) { ((S91)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L92(object o) { ((S92)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L93(object o) { ((S93)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L94(object o) { ((S94)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L95(object o) { ((S95)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L96(object o) { ((S96)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L97(object o) { ((S97)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L98(object o) { ((S98)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L99(object o) { ((S99)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L100(object o) { ((S100)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L101(object o) { ((S101)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L102(object o) { ((S102)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L103(object o) { ((S103)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L104(object o) { ((S104)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L105(object o) { ((S105)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L106(object o) { ((S106)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L107(object o) { ((S107)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L108(object o) { ((S108)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L109(object o) { ((S109)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L110(object o) { ((S110)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L111(object o) { ((S111)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L112(object o) { ((S112)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L113(object o) { ((S113)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L114(object o) { ((S114)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L115(object o) { ((S115)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L116(object o) { ((S116)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L117(object o) { ((S117)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L118(object o) { ((S118)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L119(object o) { ((S119)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L120(object o) { ((S120)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L121(object o) { ((S121)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L122(object o) { ((S122)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L123(object o) { ((S123)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L124(object o) { ((S124)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L125(object o) { ((S125)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L126(object o) { ((S126)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L127(object o) { ((S127)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L128(object o) { ((S128)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L129(object o) { ((S129)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L130(object o) { ((S130)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L131(object o) { ((S131)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L132(object o) { ((S132)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L133(object o) { ((S133)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L134(object o) { ((S134)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L135(object o) { ((S135)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L136(object o) { ((S136)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L137(object o) { ((S137)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L138(object o) { ((S138)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L139(object o) { ((S139)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L140(object o) { ((S140)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L141(object o) { ((S141)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L142(object o) { ((S142)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L143(object o) { ((S143)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L144(object o) { ((S144)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L145(object o) { ((S145)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L146(object o) { ((S146)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L147(object o) { ((S147)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L148(object o) { ((S148)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L149(object o) { ((S149)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L150(object o) { ((S150)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L151(object o) { ((S151)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L152(object o) { ((S152)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L153(object o) { ((S153)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L154(object o) { ((S154)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L155(object o) { ((S155)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L156(object o) { ((S156)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L157(object o) { ((S157)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L158(object o) { ((S158)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L159(object o) { ((S159)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L160(object o) { ((S160)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L161(object o) { ((S161)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L162(object o) { ((S162)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L163(object o) { ((S163)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L164(object o) { ((S164)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L165(object o) { ((S165)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L166(object o) { ((S166)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L167(object o) { ((S167)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L168(object o) { ((S168)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L169(object o) { ((S169)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L170(object o) { ((S170)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L171(object o) { ((S171)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L172(object o) { ((S172)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L173(object o) { ((S173)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L174(object o) { ((S174)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L175(object o) { ((S175)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L176(object o) { ((S176)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L177(object o) { ((S177)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L178(object o) { ((S178)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L179(object o) { ((S179)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L180(object o) { ((S180)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L181(object o) { ((S181)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L182(object o) { ((S182)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L183(object o) { ((S183)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L184(object o) { ((S184)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L185(object o) { ((S185)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L186(object o) { ((S186)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L187(object o) { ((S187)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L188(object o) { ((S188)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L189(object o) { ((S189)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L190(object o) { ((S190)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L191(object o) { ((S191)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L192(object o) { ((S192)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L193(object o) { ((S193)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L194(object o) { ((S194)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L195(object o) { ((S195)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L196(object o) { ((S196)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L197(object o) { ((S197)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L198(object o) { ((S198)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L199(object o) { ((S199)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L200(object o) { ((S200)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L201(object o) { ((S201)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L202(object o) { ((S202)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L203(object o) { ((S203)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L204(object o) { ((S204)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L205(object o) { ((S205)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L206(object o) { ((S206)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L207(object o) { ((S207)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L208(object o) { ((S208)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L209(object o) { ((S209)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L210(object o) { ((S210)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L211(object o) { ((S211)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L212(object o) { ((S212)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L213(object o) { ((S213)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L214(object o) { ((S214)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L215(object o) { ((S215)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L216(object o) { ((S216)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L217(object o) { ((S217)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L218(object o) { ((S218)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L219(object o) { ((S219)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L220(object o) { ((S220)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L221(object o) { ((S221)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L222(object o) { ((S222)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L223(object o) { ((S223)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L224(object o) { ((S224)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L225(object o) { ((S225)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L226(object o) { ((S226)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L227(object o) { ((S227)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L228(object o) { ((S228)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L229(object o) { ((S229)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L230(object o) { ((S230)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L231(object o) { ((S231)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L232(object o) { ((S232)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L233(object o) { ((S233)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L234(object o) { ((S234)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L235(object o) { ((S235)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L236(object o) { ((S236)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L237(object o) { ((S237)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L238(object o) { ((S238)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L239(object o) { ((S239)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L240(object o) { ((S240)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L241(object o) { ((S241)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L242(object o) { ((S242)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L243(object o) { ((S243)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L244(object o) { ((S244)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L245(object o) { ((S245)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L246(object o) { ((S246)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L247(object o) { ((S247)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L248(object o) { ((S248)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L249(object o) { ((S249)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L250(object o) { ((S250)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L251(object o) { ((S251)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L252(object o) { ((S252)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L253(object o) { ((S253)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L254(object o) { ((S254)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L255(object o) { ((S255)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L256(object o) { ((S256)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L257(object o) { ((S257)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L258(object o) { ((S258)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L259(object o) { ((S259)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L260(object o) { ((S260)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L261(object o) { ((S261)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L262(object o) { ((S262)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L263(object o) { ((S263)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L264(object o) { ((S264)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L265(object o) { ((S265)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L266(object o) { ((S266)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L267(object o) { ((S267)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L268(object o) { ((S268)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L269(object o) { ((S269)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L270(object o) { ((S270)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L271(object o) { ((S271)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L272(object o) { ((S272)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L273(object o) { ((S273)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L274(object o) { ((S274)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L275(object o) { ((S275)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L276(object o) { ((S276)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L277(object o) { ((S277)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L278(object o) { ((S278)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L279(object o) { ((S279)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L280(object o) { ((S280)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L281(object o) { ((S281)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L282(object o) { ((S282)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L283(object o) { ((S283)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L284(object o) { ((S284)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L285(object o) { ((S285)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L286(object o) { ((S286)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L287(object o) { ((S287)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L288(object o) { ((S288)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L289(object o) { ((S289)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L290(object o) { ((S290)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L291(object o) { ((S291)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L292(object o) { ((S292)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L293(object o) { ((S293)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L294(object o) { ((S294)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L295(object o) { ((S295)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L296(object o) { ((S296)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L297(object o) { ((S297)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L298(object o) { ((S298)o).ReleaseBoundObjects(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void L299(object o) { ((S299)o).ReleaseBoundObjects(); }
    public static void Load()
    {
        object o; CreateBindCtx(0, out o);
        P.Together(0); L0(o);
        P.Together(10); L1(o);
        P.Together(40); L2(o);
        P.Together(90); L3(o);
        P.Together(0); L4(o);
        P.Together(50); L5(o);
        P.Together(120); L6(o);
        P.Together(210); L7(o);
        P.Together(0); L8(o);
        P.Together(90); L9(o);
        P.Together(200); L10(o);
        P.Together(330); L11(o);
        P.Together(0); L12(o);
        P.Together(130); L13(o);
        P.Together(280); L14(o);
        P.Together(450); L15(o);
        P.Together(0); L16(o);
        P.Together(170); L17(o);
        P.Together(360); L18(o);
        P.Together(570); L19(o);
        P.Together(0); L20(o);
        P.Together(210); L21(o);
        P.Together(440); L22(o);
        P.Together(690); L23(o);
        P.Together(0); L24(o);
        P.Together(250); L25(o);
        P.Together(520); L26(o);
        P.Together(810); L27(o);
        P.Together(0); L28(o);
        P.Together(290); L29(o);
        P.Together(600); L30(o);
        P.Together(930); L31(o);
        P.Together(0); L32(o);
        P.Together(330); L33(o);
        P.Together(680); L34(o);
        P.Together(1050); L35(o);
        P.Together(0); L36(o);
        P.Together(370); L37(o);
        P.Together(760); L38(o);
        P.Together(1170); L39(o);
        P.Together(0); L40(o);
        P.Together(410); L41(o);
        P.Together(840); L42(o);
        P.Together(1290); L43(o);
        P.Together(0); L44(o);
        P.Together(450); L45(o);
        P.Together(920); L46(o);
        P.Together(1410); L47(o);
        P.Together(0); L48(o);
        P.Together(490); L49(o);
        P.Together(1000); L50(o);
        P.Together(1530); L51(o);
        P.Together(0); L52(o);
        P.Together(530); L53(o);
        P.Together(1080); L54(o);
        P.Together(1650); L55(o);
        P.Together(0); L56(o);
        P.Together(570); L57(o);
        P.Together(1160); L58(o);
        P.Together(1770); L59(o);
        P.Together(0); L60(o);
        P.Together(610); L61(o);
        P.Together(1240); L62(o);
        P.Together(1890); L63(o);
        P.Together(0); L64(o);
        P.Together(650); L65(o);
        P.Together(1320); L66(o);
        P.Together(2010); L67(o);
        P.Together(0); L68(o);
        P.Together(690); L69(o);
        P.Together(1400); L70(o);
        P.Together(2130); L71(o);
        P.Together(0); L72(o);
        P.Together(730); L73(o);
        P.Together(1480); L74(o);
        P.Together(2250); L75(o);
        P.Together(0); L76(o);
        P.Together(770); L77(o);
        P.Together(1560); L78(o);
        P.Together(2370); L79(o);
        P.Together(0); L80(o);
        P.Together(810); L81(o);
        P.Together(1640); L82(o);
        P.Together(2490); L83(o);
        P.Together(0); L84(o);
        P.Together(850); L85(o);
        P.Together(1720); L86(o);
        P.Together(2610); L87(o);
        P.Together(0); L88(o);
        P.Together(890); L89(o);
        P.Together(1800); L90(o);
        P.Together(2730); L91(o);
        P.Together(0); L92(o);
        P.Together(930); L93(o);
        P.Together(1880); L94(o);
        P.Together(2850); L95(o);
        P.Together(0); L96(o);
        P.Together(970); L97(o);
        P.Together(1960); L98(o);
        P.Together(2970); L99(o);
        P.Together(0); L100(o);
        P.Together(1010); L101(o);
        P.Together(2040); L102(o);
        P.Together(3090); L103(o);
        P.Together(0); L104(o);
        P.Together(1050); L105(o);
        P.Together(2120); L106(o);
        P.Together(3210); L107(o);
        P.Together(0); L108(o);
        P.Together(1090); L109(o);
        P.Together(2200); L110(o);
        P.Together(3330); L111(o);
        P.Together(0); L112(o);
        P.Together(1130); L113(o);
        P.Together(2280); L114(o);
        P.Together(3450); L115(o);
        P.Together(0); L116(o);
        P.Together(1170); L117(o);
        P.Together(2360); L118(o);
        P.Together(3570); L119(o);
        P.Together(0); L120(o);
        P.Together(1210); L121(o);
        P.Together(2440); L122(o);
        P.Together(3690); L123(o);
        P.Together(0); L124(o);
        P.Together(1250); L125(o);
        P.Together(2520); L126(o);
        P.Together(3810); L127(o);
        P.Together(0); L128(o);
        P.Together(1290); L129(o);
        P.Together(2600); L130(o);
        P.Together(3930); L131(o);
        P.Together(0); L132(o);
        P.Together(1330); L133(o);
        P.Together(2680); L134(o);
        P.Together(4050); L135(o);
        P.Together(0); L136(o);
        P.Together(1370); L137(o);
        P.Together(2760); L138(o);
        P.Together(4170); L139(o);
        P.Together(0); L140(o);
        P.Together(1410); L141(o);
        P.Together(2840); L142(o);
        P.Together(4290); L143(o);
        P.Together(0); L144(o);
        P.Together(1450); L145(o);
        P.Together(2920); L146(o);
        P.Together(4410); L147(o);
        P.Together(0); L148(o);
        P.Together(1490); L149(o);
        P.Together(3000); L150(o);
        P.Together(4530); L151(o);
        P.Together(0); L152(o);
        P.Together(1530); L153(o);
        P.Together(3080); L154(o);
        P.Together(4650); L155(o);
        P.Together(0); L156(o);
        P.Together(1570); L157(o);
        P.Together(3160); L158(o);
        P.Together(4770); L159(o);
        P.Together(0); L160(o);
        P.Together(1610); L161(o);
        P.Together(3240); L162(o);
        P.Together(4890); L163(o);
        P.Together(0); L164(o);
        P.Together(1650); L165(o);
        P.Together(3320); L166(o);
        P.Together(5010); L167(o);
        P.Together(0); L168(o);
        P.Together(1690); L169(o);
        P.Together(3400); L170(o);
        P.Together(5130); L171(o);
        P.Together(0); L172(o);
        P.Together(1730); L173(o);
        P.Together(3480); L174(o);
        P.Together(5250); L175(o);
        P.Together(0); L176(o);
        P.Together(1770); L177(o);
        P.Together(3560); L178(o);
        P.Together(5370); L179(o);
        P.Together(0); L180(o);
        P.Together(1810); L181(o);
        P.Together(3640); L182(o);
        P.Together(5490); L183(o);
        P.Together(0); L184(o);
        P.Together(1850); L185(o);
        P.Together(3720); L186(o);
        P.Together(5610); L187(o);
        P.Together(0); L188(o);
        P.Together(1890); L189(o);
        P.Together(3800); L190(o);
        P.Together(5730); L191(o);
        P.Together(0); L192(o);
        P.Together(1930); L193(o);
        P.Together(3880); L194(o);
        P.Together(5850); L195(o);
        P.Together(0); L196(o);
        P.Together(1970); L197(o);
        P.Together(3960); L198(o);
        P.Together(5970); L199(o);
        P.Together(0); L200(o);
        P.Together(2010); L201(o);
        P.Together(4040); L202(o);
        P.Together(6090); L203(o);
        P.Together(0); L204(o);
        P.Together(2050); L205(o);
        P.Together(4120); L206(o);
        P.Together(6210); L207(o);
        P.Together(0); L208(o);
        P.Together(2090); L209(o);
        P.Together(4200); L210(o);
        P.Together(6330); L211(o);
        P.Together(0); L212(o);
        P.Together(2130); L213(o);
        P.Together(4280); L214(o);
        P.Together(6450); L215(o);
        P.Together(0); L216(o);
        P.Together(2170); L217(o);
        P.Together(4360); L218(o);
        P.Together(6570); L219(o);
        P.Together(0); L220(o);
        P.Together(2210); L221(o);
        P.Together(4440); L222(o);
        P.Together(6690); L223(o);
        P.Together(0); L224(o);
        P.Together(2250); L225(o);
        P.Together(4520); L226(o);
        P.Together(6810); L227(o);
        P.Together(0); L228(o);
        P.Together(2290); L229(o);
        P.Together(4600); L230(o);
        P.Together(6930); L231(o);
        P.Together(0); L232(o);
        P.Together(2330); L233(o);
        P.Together(4680); L234(o);
        P.Together(7050); L235(o);
        P.Together(0); L236(o);
        P.Together(2370); L237(o);
        P.Together(4760); L238(o);
        P.Together(7170); L239(o);
        P.Together(0); L240(o);
        P.Together(2410); L241(o);
        P.Together(4840); L242(o);
        P.Together(7290); L243(o);
        P.Together(0); L244(o);
        P.Together(2450); L245(o);
        P.Together(4920); L246(o);
        P.Together(7410); L247(o);
        P.Together(0); L248(o);
        P.Together(2490); L249(o);
        P.Together(5000); L250(o);
        P.Together(7530); L251(o);
        P.Together(0); L252(o);
        P.Together(2530); L253(o);
        P.Together(5080); L254(o);
        P.Together(7650); L255(o);
        P.Together(0); L256(o);
        P.Together(2570); L257(o);
        P.Together(5160); L258(o);
        P.Together(7770); L259(o);
        P.Together(0); L260(o);
        P.Together(2610); L261(o);
        P.Together(5240); L262(o);
        P.Together(7890); L263(o);
        P.Together(0); L264(o);
        P.Together(2650); L265(o);
        P.Together(5320); L266(o);
        P.Together(8010); L267(o);
        P.Together(0); L268(o);
        P.Together(2690); L269(o);
        P.Together(5400); L270(o);
        P.Together(8130); L271(o);
        P.Together(0); L272(o);
        P.Together(2730); L273(o);
        P.Together(5480); L274(o);
        P.Together(8250); L275(o);
        P.Together(0); L276(o);
        P.Together(2770); L277(o);
        P.Together(5560); L278(o);
        P.Together(8370); L279(o);
        P.Together(0); L280(o);
        P.Together(2810); L281(o);
        P.Together(5640); L282(o);
        P.Together(8490); L283(o);
        P.Together(0); L284(o);
        P.Together(2850); L285(o);
        P.Together(5720); L286(o);
        P.Together(8610); L287(o);
        P.Together(0); L288(o);
        P.Together(2890); L289(o);
        P.Together(5800); L290(o);
        P.Together(8730); L291(o);
        P.Together(0); L292(o);
        P.Together(2930); L293(o);
        P.Together(5880); L294(o);
        P.Together(8850); L295(o);
        P.Together(0); L296(o);
        P.Together(2970); L297(o);
        P.Together(5960); L298(o);
        P.Together(8970); L299(o);
    }
}
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S0 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S1 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S2 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S3 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S4 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S5 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S6 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S7 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S8 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S9 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S10 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S11 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S12 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S13 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S14 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S15 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S16 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S17 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S18 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S19 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S20 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S21 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S22 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S23 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S24 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S25 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S26 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S27 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S28 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S29 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S30 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S31 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S32 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S33 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S34 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S35 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S36 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S37 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S38 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S39 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S40 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S41 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S42 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S43 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S44 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S45 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S46 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S47 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S48 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S49 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S50 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S51 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S52 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S53 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S54 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S55 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S56 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S57 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S58 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S59 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S60 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S61 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S62 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S63 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S64 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S65 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S66 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S67 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S68 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S69 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S70 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S71 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S72 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S73 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S74 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S75 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S76 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S77 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S78 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S79 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S80 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S81 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S82 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S83 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S84 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S85 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S86 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S87 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S88 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S89 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S90 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S91 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S92 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S93 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S94 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S95 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S96 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S97 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S98 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S99 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S100 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S101 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S102 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S103 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S104 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S105 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S106 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S107 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S108 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S109 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S110 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S111 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S112 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S113 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S114 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S115 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S116 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S117 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S118 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S119 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S120 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S121 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S122 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S123 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S124 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S125 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S126 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S127 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S128 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S129 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S130 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S131 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S132 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S133 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S134 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S135 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S136 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S137 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S138 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S139 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S140 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S141 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S142 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S143 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S144 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S145 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S146 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S147 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S148 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S149 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S150 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S151 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S152 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S153 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S154 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S155 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S156 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S157 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S158 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S159 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S160 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S161 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S162 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S163 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S164 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S165 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S166 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S167 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S168 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S169 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S170 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S171 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S172 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S173 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S174 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S175 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S176 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S177 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S178 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S179 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S180 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S181 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S182 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S183 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S184 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S185 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S186 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S187 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S188 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S189 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S190 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S191 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S192 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S193 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S194 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S195 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S196 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S197 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S198 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S199 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S200 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S201 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S202 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S203 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S204 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S205 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S206 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S207 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S208 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S209 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S210 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S211 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S212 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S213 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S214 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S215 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S216 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S217 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S218 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S219 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S220 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S221 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S222 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S223 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S224 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S225 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S226 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S227 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S228 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S229 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S230 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S231 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S232 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S233 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S234 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S235 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S236 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S237 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S238 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S239 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S240 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S241 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S242 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S243 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S244 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S245 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S246 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S247 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S248 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S249 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S250 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S251 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S252 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S253 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S254 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S255 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S256 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S257 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S258 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S259 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S260 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S261 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S262 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S263 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S264 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S265 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S266 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S267 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S268 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S269 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S270 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S271 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S272 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S273 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S274 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S275 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S276 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S277 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S278 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S279 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S280 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S281 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S282 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S283 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S284 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S285 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S286 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S287 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S288 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S289 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S290 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S291 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S292 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S293 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S294 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S295 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S296 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S297 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S298 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
[ComImport, Guid("0000000e-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface S299 { void RegisterObjectBound(IntPtr o); void RevokeObjectBound(IntPtr o); void ReleaseBoundObjects(); }
