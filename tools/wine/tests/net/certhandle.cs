// certhandle.cs: the handle of a certificate is one of Windows', which a program may give to crypt32.dll (nisse-wine-mono, N-927t). Answers of Windows: certhandle.windows
// SPDX-License-Identifier: GPL-2.0-or-later
// REF: -r:System.Core.dll -r:System.IdentityModel.dll
using System;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Security.Cryptography.X509Certificates;
using System.Text;

static class P
{
    [StructLayout(LayoutKind.Sequential)] struct Context { public int Encoding; public IntPtr Data; public int Size; public IntPtr Info, Store; }
    [DllImport("crypt32.dll", CharSet = CharSet.Unicode)] static extern int CertGetNameStringW(IntPtr c, int type, int flags, IntPtr para, StringBuilder s, int n);
    [DllImport("crypt32.dll")] static extern IntPtr CertDuplicateCertificateContext(IntPtr c);
    [DllImport("crypt32.dll")] static extern bool CertFreeCertificateContext(IntPtr c);
    [DllImport("crypt32.dll")] static extern IntPtr CertOpenStore(IntPtr provider, int encoding, IntPtr prov, int flags, IntPtr para);
    [DllImport("crypt32.dll")] static extern bool CertAddCertificateLinkToStore(IntPtr store, IntPtr c, int how, IntPtr made);
    [DllImport("crypt32.dll")] static extern IntPtr CertEnumCertificatesInStore(IntPtr store, IntPtr last);
    [DllImport("crypt32.dll")] static extern bool CertCloseStore(IntPtr store, int flags);
    [DllImport("crypt32.dll", SetLastError = true)] static extern bool CertGetCertificateContextProperty(IntPtr c, int id, IntPtr data, ref int n);

    [DllImport("crypt32.dll", SetLastError = true)] static extern bool CryptAcquireCertificatePrivateKey(IntPtr c, int flags, IntPtr para, out IntPtr key, out int spec, out bool free);

    static void Say(string what, Func<object> f)
    {
        string s; try { s = Convert.ToString(f()); } catch (Exception e) { s = e.GetType().Name; }
        Console.WriteLine("  " + what + ": " + s);
    }
    static string Name(IntPtr c) { var s = new StringBuilder(200); CertGetNameStringW(c, 4, 0, IntPtr.Zero, s, 200); return s.ToString(); }

    static void Look(string head, X509Certificate2 c)
    {
        Console.WriteLine(head);
        Say("it has one, always the same", () => (c.Handle != IntPtr.Zero) + " " + (c.Handle == c.Handle));
        Say("its name", () => Name(c.Handle));
        Say("its data", () => { var x = (Context)Marshal.PtrToStructure(c.Handle, typeof(Context)); var b = new byte[x.Size]; Marshal.Copy(x.Data, b, 0, b.Length); return x.Encoding + " " + (Convert.ToBase64String(b) == Convert.ToBase64String(c.RawData)); });
        Say("made from it", () => { var d = new X509Certificate2(c.Handle); return d.Subject + " " + d.Equals(c) + " " + (d.Thumbprint == c.Thumbprint) + " " + (d.Handle != IntPtr.Zero); });
        Say("a copy", () => { var d = new X509Certificate2(c); return d.Subject + " " + (d.Handle != IntPtr.Zero) + " " + Name(d.Handle); });
        Say("in a store", () =>
        {
            IntPtr s = CertOpenStore((IntPtr)2, 0, IntPtr.Zero, 0x2000, IntPtr.Zero);
            bool put = CertAddCertificateLinkToStore(s, c.Handle, 4, IntPtr.Zero); IntPtr e = CertEnumCertificatesInStore(s, IntPtr.Zero); string n = Name(e);
            e = CertEnumCertificatesInStore(s, e); CertCloseStore(s, 0); return put + " " + n + " " + (e == IntPtr.Zero);
        });
        Say("kept by another", () => { IntPtr d = CertDuplicateCertificateContext(c.Handle); string n = Name(d); return n + " " + CertFreeCertificateContext(d) + " " + Name(c.Handle); });
        Say("a private key", () => { int n = 0; return c.HasPrivateKey + " " + CertGetCertificateContextProperty(c.Handle, 2, IntPtr.Zero, ref n); });
    }

    // made for this test alone: a certificate that says nothing of anybody, and its key (password: x)
    const string Cert =
        "MIICyzCCAbOgAwIBAgIJALzRoBekRid3MA0GCSqGSIb3DQEBCwUAMCUxDjAMBgNVBAoTBW5pc3NlMRMwEQYDVQQDEwpuaXNzZSB0ZXN0MB4XDTI2MDEwMTA1MDAwMFoXDTQ2MDEwMTA1MDAwMFowJTEOMAwGA1UEChMFbmlzc2UxEzARBgNV" +
        "BAMTCm5pc3NlIHRlc3QwggEiMA0GCSqGSIb3DQEBAQUAA4IBDwAwggEKAoIBAQCiiZtg4yX36yyiPHQWTPmrZKOXX6zW0zTvPHhwqIfPLCorBc87pes+Skp6kECjFz9IIB8qtf9T7Z9mirj9iMZDbUF6DxK+n8E6Umbrgx5GR3IdLiyRN/jb" +
        "eUaVl2a3yCZjPW9lKpMG1GjD8+NBpSQ+WzC+ixRcdQtPMeLuXaj6LDyk8DBi+BgASAG6YmNcvI8Q0p3SqMrUrnm0IKFq5AX+8Dx4aPh8rYKy/WNw+s6PfEvPKBsmN7qk84mNWzY/r6B/98+E/o6eBVke7+cZVImjHlCw1HmOPy0o+MOURkpm" +
        "outzAlkokYRscHp4zQ61oG2KSAIcvoIouLrsEb5bMUitAgMBAAEwDQYJKoZIhvcNAQELBQADggEBAD7QzHutV+Ubtn05YkYAnDHvWbp7EBUGDfKtam47syNajnjYSx6HTo8tVxi/4pr/T6S4Jv5IA/4uvb/Zk1t8cTfXkrc7bsOacEcIFURt" +
        "FMHyLbZYmkUTmds3nK2d0fyhXLPjTQEyekSbmpnlEqtbU8eqxUx9P3+xHqNDgEaiaeTnDJy09IB8Sye5j7hmGoPqN1DWFOd7NAT0YxvvNW4cveDM69BpW2O0HhxKeXiLzt9T3LHjXaDwM5Yxmo7kj080lWqEyoxCxxRl4LHwaoFeZv9D3+xV" +
        "GGNtcV+WMSDqR4jX2fhBWwRLlo1tOOo64wyVRJQrenKeMRvD8+Zzx0dT1i0=";
    const string Pfx =
        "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";

    static void Main()
    {
        byte[] raw = Convert.FromBase64String(Cert), pfx = Convert.FromBase64String(Pfx);
        var c = new X509Certificate2(raw); Look("a certificate", c);
        Look("with its key", new X509Certificate2(pfx, "x"));
        Say("the key by its handle", () =>
        {
            var k = new X509Certificate2(pfx, "x"); var d = new X509Certificate2(k.Handle); byte[] b = { 1, 2, 3 };
            byte[] sign = d.GetRSAPrivateKey().SignData(b, HashAlgorithmName.SHA256, RSASignaturePadding.Pkcs1); return d.HasPrivateKey + " " + c.GetRSAPublicKey().VerifyData(b, sign, HashAlgorithmName.SHA256, RSASignaturePadding.Pkcs1);
        });
        Say("the key for Windows", () => { var k = new X509Certificate2(pfx, "x"); IntPtr key; int spec; bool free; return CryptAcquireCertificatePrivateKey(k.Handle, 0x10000, IntPtr.Zero, out key, out spec, out free) + " " + (key != IntPtr.Zero); });
        Console.WriteLine("stores");
        IntPtr m = CertOpenStore((IntPtr)2, 0, IntPtr.Zero, 0x2000, IntPtr.Zero); CertAddCertificateLinkToStore(m, c.Handle, 4, IntPtr.Zero);
        Func<IntPtr, int> count = h => { int n = 0; for (IntPtr e = CertEnumCertificatesInStore(h, IntPtr.Zero); e != IntPtr.Zero; e = CertEnumCertificatesInStore(h, e)) n++; return n; };
        X509Store t = null;
        Say("from a handle", () => { t = new X509Store(m); return t.Certificates.Count + " " + t.Certificates[0].Subject + " " + (t.StoreHandle != IntPtr.Zero) + " " + count(t.StoreHandle) + " [" + t.Name + "] " + t.Location; });
        Say("another one in it", () => { t.Add(new X509Certificate2(pfx, "x")); return t.Certificates.Count + " " + count(m); });
        Say("out again", () => { t.Remove(c); return t.Certificates.Count + " " + count(m); });
        Say("closed", () => { t.Close(); return t.Certificates.Count; });
        Say("its handle then", () => t.StoreHandle);
        Say("the first is still there", () => count(m) + " " + CertCloseStore(m, 0));
        Say("from nothing", () => new X509Store(IntPtr.Zero).Name);
        Say("one with a name", () => { using (var w = new X509Store("My", StoreLocation.CurrentUser)) { w.Open(OpenFlags.ReadOnly); return w.StoreHandle != IntPtr.Zero && count(w.StoreHandle) == w.Certificates.Count; } });
        Say("not open", () => new X509Store("My", StoreLocation.CurrentUser).StoreHandle);
        Console.WriteLine("others");
        Say("none", () => new X509Certificate2().Handle);
        Say("from nothing", () => new X509Certificate2(IntPtr.Zero).Handle);
        Say("after Reset", () => { c.Reset(); return c.Handle; });
        Say("checked by WCF", () => { System.IdentityModel.Selectors.X509CertificateValidator.ChainTrust.Validate(new X509Certificate2(raw)); return "fine"; });
        Say("or only known", () => { System.IdentityModel.Selectors.X509CertificateValidator.PeerTrust.Validate(new X509Certificate2(raw)); return "fine"; });
        for (int i = 0; i < 300; i++) { var d = new X509Certificate2(raw); if (Name(d.Handle) != "nisse test") Console.WriteLine("  wrong at " + i); if (i % 50 == 0) { GC.Collect(); GC.WaitForPendingFinalizers(); } }
        Console.WriteLine("  many: done");
    }
}
