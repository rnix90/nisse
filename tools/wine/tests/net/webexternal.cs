// webexternal.cs: a page in a WebBrowser calls the program that shows it, window.external (N-927p). Power BI Desktop makes its dialogs for data with it.
// nisse's own test; SPDX-License-Identifier: LGPL-2.1-or-later
using System; using System.Drawing; using System.Runtime.InteropServices; using System.Windows.Forms;
public static class P
{
    static int failed;
    static void Check(string what, bool good) { Console.WriteLine((good ? "ok   " : "FAIL ") + what); if (!good) failed++; }

    [ComVisible(true)] public class Host { public string Said = ""; public void Say(string s) { Said += s + ";"; } public int Add(int a, int b) { return a + b; } public string Name { get { return "nisse"; } } public Host Again { get { return this; } } }
    [ComVisible(true), ClassInterface(ClassInterfaceType.AutoDispatch)] public class Plain { public int Answer() { return 42; } }
    public interface IInner { int Twice(int n); }
    class Hidden : IInner { public int Twice(int n) { return 2 * n; } }
    [ComVisible(true)] public class Outer { public object Inner = new Hidden(); public string Kind { get { return "outer"; } } }

    class Quiet : Form { protected override bool ShowWithoutActivation { get { return true; } } protected override CreateParams CreateParams { get { var p = base.CreateParams; p.ExStyle |= 0x08000080; return p; } } }

    static string Run(WebBrowser web, object external, string script)
    {
        bool done = false; web.ObjectForScripting = external; web.ScriptErrorsSuppressed = true;
        WebBrowserDocumentCompletedEventHandler h = (s, e) => done = true; web.DocumentCompleted += h;
        web.DocumentText = "<html><head><title>-</title></head><body><script>try { document.title = String(" + script + "); } catch (e) { document.title = 'error ' + e.message; }</script></body></html>";
        var end = DateTime.Now.AddSeconds(20); while (!done && DateTime.Now < end) { Application.DoEvents(); System.Threading.Thread.Sleep(5); }
        web.DocumentCompleted -= h; return done && web.Document != null ? web.Document.Title : "no document";
    }
    static void Is(string what, string got, string want) { Check(what + (got == want ? "" : ": " + got), got == want); }

    [STAThread] static void Main()
    {
        using (var f = new Quiet { StartPosition = FormStartPosition.Manual, Location = new Point(20, 20), Size = new Size(200, 100), FormBorderStyle = FormBorderStyle.None, ShowInTaskbar = false })
        {
            var web = new WebBrowser { Dock = DockStyle.Fill }; f.Controls.Add(web); f.Show(); var host = new Host();
            Is("no object", Run(web, null, "window.external == null ? 'none' : typeof window.external"), "none");
            Is("an object is there", Run(web, host, "typeof window.external"), "object");
            Is("a method", Run(web, host, "window.external.Add(2, 3)"), "5");
            Is("a method without an answer", Run(web, host, "window.external.Say('hello')"), "undefined"); Is("  it was called", host.Said, "hello;");
            Is("a property", Run(web, host, "window.external.Name"), "nisse");
            Is("an object of an object", Run(web, host, "window.external.Again.Again.Add(4, 5)"), "9");
            Is("AutoDispatch", Run(web, new Plain(), "window.external.Answer()"), "42");
            Is("external without window", Run(web, host, "external.Add(1, 1)"), "2");
            Is("in a function that is called later", Run(web, host, "(function() { var e = window.external; return e ? e.Add(7, 1) : 'nothing'; })()"), "8");
            bool refused = false; try { web.ObjectForScripting = new Hidden(); } catch (ArgumentException) { refused = true; } Check("one that COM may not see is refused", refused);
            Is("the object of the program", (string)Run(web, new Outer(), "window.external.Kind"), "outer");
        }
        Console.WriteLine(failed == 0 ? "PASS" : "FAILED " + failed);
    }
}
