// SPDX-License-Identifier: GPL-2.0-or-later
// oledb.cs: System.Data.OleDb, of which Mono had only empty classes (nisse's own test). Only what works without a database. Not asked here, because Wine's oledb32 still answers differently: a
// provider that is not registered (Windows says "class not registered", Wine "invalid class string") and the list of all providers (Wine has no MSDAENUM).
using System;
using System.Data;
using System.Data.OleDb;

static class P
{
    static int bad;
    static void Say(string what, bool ok) { Console.WriteLine((ok ? "ok   " : "FAIL ") + what); if (!ok) bad++; }
    static void Try(string what, Func<bool> f) { try { Say(what, f()); } catch (Exception e) { Say(what + ": " + e.GetType().Name + " " + e.Message, false); } }
    static int Main()
    {
        Try("a connection string", () => { var b = new OleDbConnectionStringBuilder("Provider=MSOLAP;Data Source=localhost:1"); return b.Provider == "MSOLAP" && b.DataSource == "localhost:1"; });
        Try("a command", () => { var c = new OleDbCommand("select ?"); c.Parameters.Add("a", OleDbType.Integer).Value = 5; return c.Parameters.Count == 1 && c.Parameters[0].DbType == DbType.Int32 && c.Parameters[0].OleDbType == OleDbType.Integer; });
        Try("closed", () => new OleDbConnection("Provider=NisseNoSuchProvider").State == ConnectionState.Closed);
        Try("no provider", () => { try { new OleDbConnection("Data Source=x").Open(); return false; } catch (ArgumentException) { return true; } });
        Try("the factory", () => OleDbFactory.Instance.CreateConnection() is OleDbConnection);
        Console.WriteLine(bad == 0 ? "PASS" : "FAILED " + bad);
        return bad;
    }
}
