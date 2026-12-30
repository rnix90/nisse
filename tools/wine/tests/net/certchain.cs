// SPDX-License-Identifier: GPL-2.0-or-later
// certchain.cs: a .NET program checks a chain of certificates itself (X509Chain). Mono always said no for the chain it hands to a callback, and failed when revocation was to be checked; Power BI
// Desktop refused every connection (nisse's own test). Bad certificates have to be refused exactly as on Windows: the certificates below, made for this test, have an unknown root, one is out of
// date and one has a forged signature. What it prints on Windows is in certchain.windows.
//   certchain.exe          the certificates below
//   certchain.exe HOST...  those of servers, with revocation checked (needs the internet)
using System;
using System.Net.Security;
using System.Net.Sockets;
using System.Security.Authentication;
using System.Security.Cryptography;
using System.Security.Cryptography.X509Certificates;

static class P
{
    static readonly X509Certificate2 root = new X509Certificate2(Convert.FromBase64String(
        "MIIBnDCCAUGgAwIBAgIUMPEJC7rP2OGwBbZ0zpR0a2cMk2UwCgYIKoZIzj0EAwIwGjEYMBYGA1UEAwwPbmlzc2UgdGVzdCByb290MCAXDTI2MDEwMTAwMDAwMFoYDzIxMjYwMTAxMDAwMDAwWjAaMRgwFgYDVQQDDA9uaXNzZS" +
        "B0ZXN0IHJvb3QwWTATBgcqhkjOPQIBBggqhkjOPQMBBwNCAASb+k1N8tkikMqzZw0DkD/T133bqjrHCtQLRkrssbihrTUzbW8HAWe5dufanmaBHrjHHUPDgbFxj4V6kuBMFkcvo2MwYTAfBgNVHSMEGDAWgBSUNDVOLwZrl23A" +
        "sSTZMzfipqlJiTAPBgNVHRMBAf8EBTADAQH/MA4GA1UdDwEB/wQEAwIBBjAdBgNVHQ4EFgQUlDQ1Ti8Ga5dtwLEk2TM34qapSYkwCgYIKoZIzj0EAwIDSQAwRgIhANI9JaTqzzewpRkkkCkNXJcmU4pvhfz+LdmG8VI7tRPSAi" +
        "EAiLJr6eebDt2hwPkcGxjDj+XGRhg4OGoz5kMr52PPDsk="));
    static readonly X509Certificate2 mid = new X509Certificate2(Convert.FromBase64String(
        "MIIBlzCCAT6gAwIBAgIJAI7/TjC7CNnWMAoGCCqGSM49BAMCMBoxGDAWBgNVBAMMD25pc3NlIHRlc3Qgcm9vdDAgFw0yNjAxMDEwMDAwMDBaGA8yMTI2MDEwMTAwMDAwMFowIjEgMB4GA1UEAwwXbmlzc2UgdGVzdCBpbnRlcm" +
        "1lZGlhdGUwWTATBgcqhkjOPQIBBggqhkjOPQMBBwNCAARqhFx27svuNR4mxUImNWo1C09uxjFoiElpNwZDoS5zaEQ9IHced554dHsAUc+Y8eRF+sWQjXtLmE3Up4wuuIJNo2MwYTAPBgNVHRMBAf8EBTADAQH/MA4GA1UdDwEB" +
        "/wQEAwIBBjAdBgNVHQ4EFgQUCSJL2p2OQyOXefK/GH7cFouEhpEwHwYDVR0jBBgwFoAUlDQ1Ti8Ga5dtwLEk2TM34qapSYkwCgYIKoZIzj0EAwIDRwAwRAIgMNgJ0DI8EpWHpADprneHsChDRVUAGwIrmL92QG+cqrMCIHWYPJ" +
        "6D2re+lR+GR7Ji/BvuIOgNIahpj7ztyOYkNNk2"));
    static readonly X509Certificate2 leaf = new X509Certificate2(Convert.FromBase64String(
        "MIIBwjCCAWigAwIBAgIJANEP+zc/NZw2MAoGCCqGSM49BAMCMCIxIDAeBgNVBAMMF25pc3NlIHRlc3QgaW50ZXJtZWRpYXRlMCAXDTI2MDEwMTAwMDAwMFoYDzIxMjYwMTAxMDAwMDAwWjAXMRUwEwYDVQQDDAx0ZXN0Lmludm" +
        "FsaWQwWTATBgcqhkjOPQIBBggqhkjOPQMBBwNCAATJ1KGeQq3BTEt2zPR9CdmTAQiR1/JRghbOm4N0V5MR6R3tPbzYty6mP5vUZ/gBlZVTjKhhJ0FLjifwlDi09DVlo4GPMIGMMAwGA1UdEwEB/wQCMAAwDgYDVR0PAQH/BAQD" +
        "AgeAMBMGA1UdJQQMMAoGCCsGAQUFBwMBMBcGA1UdEQQQMA6CDHRlc3QuaW52YWxpZDAdBgNVHQ4EFgQUMOPDnCT5/IsfBrQvlk5tcRCnZAIwHwYDVR0jBBgwFoAUCSJL2p2OQyOXefK/GH7cFouEhpEwCgYIKoZIzj0EAwIDSA" +
        "AwRQIhAOA7M4svaykDKoxjrWBE3nlSm2GRMh1XYEzt/uMh4rDOAiBPo7Zb5rDRqXTq4dldqiBQpNheAwQjMRonH1XR1LE0mQ=="));
    static readonly X509Certificate2 old = new X509Certificate2(Convert.FromBase64String(
        "MIIBvjCCAWWgAwIBAgIJAPfzrydr95R4MAoGCCqGSM49BAMCMCIxIDAeBgNVBAMMF25pc3NlIHRlc3QgaW50ZXJtZWRpYXRlMB4XDTIwMDEwMTAwMDAwMFoXDTIxMDEwMTAwMDAwMFowFjEUMBIGA1UEAwwLb2xkLmludmFsaW" +
        "QwWTATBgcqhkjOPQIBBggqhkjOPQMBBwNCAARvfsvBvdI2Cwm0+4gIWsCHmDC8MmJXzrkqeYz2hMU4seIt30eEd0MuN6aPeQIW+xe3QWjP78sT1uX9vNDJf/7eo4GPMIGMMAwGA1UdEwEB/wQCMAAwDgYDVR0PAQH/BAQDAgeA" +
        "MBMGA1UdJQQMMAoGCCsGAQUFBwMBMBcGA1UdEQQQMA6CDHRlc3QuaW52YWxpZDAdBgNVHQ4EFgQUxcA8t4K6ilETyFlb9K2Yi3b07hwwHwYDVR0jBBgwFoAUCSJL2p2OQyOXefK/GH7cFouEhpEwCgYIKoZIzj0EAwIDRwAwRA" +
        "IgPRCnLhDBHkQpSuDpcDn2SgfPI128lIznnaHJSyprCwECICeAO7G00MZzl/t3BBpxPLlOtrdv6+h8c/gxGKbChQR/"));
    static readonly X509Certificate2 forged = new X509Certificate2(Convert.FromBase64String(
        "MIIBwjCCAWigAwIBAgIJANEP+zc/NZw2MAoGCCqGSM49BAMCMCIxIDAeBgNVBAMMF25pc3NlIHRlc3QgaW50ZXJtZWRpYXRlMCAXDTI2MDEwMTAwMDAwMFoYDzIxMjYwMTAxMDAwMDAwWjAXMRUwEwYDVQQDDAx0ZXN0Lmludm" +
        "FsaWQwWTATBgcqhkjOPQIBBggqhkjOPQMBBwNCAATJ1KGeQq3BTEt2zPR9CdmTAQiR1/JRghbOm4N0V5MR6R3tPbzYty6mP5vUZ/gBlZVTjKhhJ0FLjifwlDi09DVlo4GPMIGMMAwGA1UdEwEB/wQCMAAwDgYDVR0PAQH/BAQD" +
        "AgeAMBMGA1UdJQQMMAoGCCsGAQUFBwMBMBcGA1UdEQQQMA6CDHRlc3QuaW52YWxpZDAdBgNVHQ4EFgQUMOPDnCT5/IsfBrQvlk5tcRCnZAIwHwYDVR0jBBgwFoAUCSJL2p2OQyOXefK/GH7cFouEhpEwCgYIKoZIzj0EAwIDSA" +
        "AwRQIhAOA7M4svaykDKoxjrWBE3nlSm2GRMh1XYEzt/uMh4rDOAiBPo7Zb5rDRqXTq4dldqiBQpNheAwQjMRsnH1XR1LE0mQ=="));

    static string Status(X509ChainStatus[] all) { X509ChainStatusFlags f = 0; foreach (X509ChainStatus s in all) f |= s.Status; return f.ToString(); }
    static void Show(string what, X509Chain c, X509Certificate2 cert)
    {
        string line;
        try
        {
            bool ok = c.Build(cert); line = ok + ", " + Status(c.ChainStatus) + ", " + c.ChainElements.Count + ":";
            foreach (X509ChainElement e in c.ChainElements) line += " " + e.Certificate.GetNameInfo(X509NameType.SimpleName, false) + " (" + Status(e.ChainElementStatus) + ")";
        }
        catch (Exception e) { line = e.GetType().Name + " " + e.Message; }
        Console.WriteLine(what + ": " + line);
    }
    static X509Chain Chain(params X509Certificate2[] extra) { var c = new X509Chain(); c.ChainPolicy.RevocationMode = X509RevocationMode.NoCheck; c.ChainPolicy.ExtraStore.AddRange(extra); return c; }
    static X509Chain With(this X509Chain c, X509VerificationFlags f) { c.ChainPolicy.VerificationFlags = f; return c; }
    static X509Chain For(this X509Chain c, string purpose) { c.ChainPolicy.ApplicationPolicy.Add(new Oid(purpose)); return c; }

    static void Server(string host)
    {
        var tcp = new TcpClient(host, 443);
        var ssl = new SslStream(tcp.GetStream(), false, (o, cert, given, errors) =>
        {
            var leaf = new X509Certificate2(cert); var extra = new X509Certificate2[given.ChainElements.Count]; for (int i = 0; i < extra.Length; i++) extra[i] = given.ChainElements[i].Certificate;
            Console.WriteLine(host + ": " + errors);
            foreach (X509RevocationMode m in new[] { X509RevocationMode.NoCheck, X509RevocationMode.Online }) { X509Chain x = Chain(extra); x.ChainPolicy.RevocationMode = m; Show("  own, " + m, x, leaf); }
            given.ChainPolicy.RevocationMode = X509RevocationMode.NoCheck; Show("  the one given", given, leaf);
            return true;
        });
        try { ssl.AuthenticateAsClient(host, null, (SslProtocols)3072, false); } catch (Exception e) { Console.WriteLine("  " + e.GetType().Name + " " + e.Message); }
        tcp.Close();
    }

    static int Main(string[] args)
    {
        if (args.Length > 0) { foreach (string h in args) try { Server(h); } catch (Exception e) { Console.WriteLine(h + ": " + e.Message); } return 0; }
        Show("unknown root", Chain(mid, root), leaf);
        Show("unknown root allowed", Chain(mid, root).With(X509VerificationFlags.AllowUnknownCertificateAuthority), leaf);
        Show("the root not given", Chain(mid), leaf);
        Show("the root not given, allowed", Chain(mid).With(X509VerificationFlags.AllowUnknownCertificateAuthority), leaf);
        Show("nothing given", Chain(), leaf);
        Show("out of date", Chain(mid, root), old);
        Show("out of date, unknown root allowed", Chain(mid, root).With(X509VerificationFlags.AllowUnknownCertificateAuthority), old);
        Show("out of date, both allowed", Chain(mid, root).With(X509VerificationFlags.AllowUnknownCertificateAuthority | X509VerificationFlags.IgnoreNotTimeValid), old);
        Show("forged", Chain(mid, root), forged);
        Show("forged, unknown root allowed", Chain(mid, root).With(X509VerificationFlags.AllowUnknownCertificateAuthority), forged);
        Show("for servers", Chain(mid, root).With(X509VerificationFlags.AllowUnknownCertificateAuthority).For("1.3.6.1.5.5.7.3.1"), leaf);
        Show("for e-mail", Chain(mid, root).With(X509VerificationFlags.AllowUnknownCertificateAuthority).For("1.3.6.1.5.5.7.3.4"), leaf);
        Show("for e-mail, allowed", Chain(mid, root).With(X509VerificationFlags.AllowUnknownCertificateAuthority | X509VerificationFlags.IgnoreWrongUsage).For("1.3.6.1.5.5.7.3.4"), leaf);
        Show("the root itself", Chain(), root);
        X509Chain online = Chain(mid, root).With(X509VerificationFlags.AllowUnknownCertificateAuthority); online.ChainPolicy.RevocationMode = X509RevocationMode.Offline; Show("no list of revoked ones", online, leaf);
        X509Chain twice = Chain(mid, root); twice.Build(leaf); Show("built twice", twice, mid);
        twice.Reset(); Console.WriteLine("reset: " + twice.ChainElements.Count + " " + twice.ChainStatus.Length);
        return 0;
    }
}
