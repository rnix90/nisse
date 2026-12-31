// nodomain.cs: what a computer that belongs to no company network says when a program asks for that network (N-927p: the sign-in of LabVIEW does, and goes on when it is told that there is none). Only for such a computer.
// SPDX-License-Identifier: GPL-2.0-or-later
using System; using System.DirectoryServices.ActiveDirectory;
static class P
{
    static void Try(string what, Func<object> f) { string s; try { s = "gives " + f(); } catch (Exception e) { s = e.GetType().Name + (e.InnerException != null ? " with " + e.InnerException.GetType().Name : "") + (e is ActiveDirectoryObjectNotFoundException ? ", type " + (((ActiveDirectoryObjectNotFoundException)e).Type?.Name ?? "none") + ", name " + (((ActiveDirectoryObjectNotFoundException)e).Name ?? "none") : ""); } Console.WriteLine(what + ": " + s); }
    static DirectoryContext C(DirectoryContextType t) { return new DirectoryContext(t); }
    static void Main()
    {
        Try("the domain of the computer", () => Domain.GetComputerDomain());
        Try("the domain of the user", () => Domain.GetCurrentDomain());
        Try("the domain of a context", () => Domain.GetDomain(C(DirectoryContextType.Domain)));
        Try("the forest of the user", () => Forest.GetCurrentForest());
        Try("the forest of a context", () => Forest.GetForest(C(DirectoryContextType.Forest)));
        Try("the site of the computer", () => ActiveDirectorySite.GetComputerSite());
        Try("the schema", () => ActiveDirectorySchema.GetCurrentSchema());
        Try("a domain of no context", () => Domain.GetDomain(null));
        Try("a domain of a forest", () => Domain.GetDomain(C(DirectoryContextType.Forest)));
        Try("a controller", () => DomainController.FindOne(C(DirectoryContextType.Domain)));
        Try("a context", () => { var c = C(DirectoryContextType.Domain); return c.ContextType + ", name " + (c.Name ?? "none") + ", user " + (c.UserName ?? "none"); });
        Try("a context of a server without a name", () => C(DirectoryContextType.DirectoryServer).ContextType);
        Try("a context with a name", () => { var c = new DirectoryContext(DirectoryContextType.Domain, "example.invalid"); return c.ContextType + ", name " + c.Name; });
        Try("a context with an empty name", () => new DirectoryContext(DirectoryContextType.Domain, "").Name);
        Try("a context with no name", () => new DirectoryContext(DirectoryContextType.Domain, (string)null).Name);
    }
}
