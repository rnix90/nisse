// When a page of the old web control is complete, for its program and for its own scripts (N-927p). Windows' answers: loaded.windows.
using System; using System.Drawing; using System.Windows.Forms; using System.Runtime.InteropServices;
public static class P
{
    [ComVisible(true)] public class Host { public void Say(string s) { Console.WriteLine("  " + s); } }
    [STAThread] static void Main()
    {
        var f = new Form { StartPosition = FormStartPosition.Manual, Location = new Point(20, 20), Size = new Size(200, 100), FormBorderStyle = FormBorderStyle.None, ShowInTaskbar = false }; var web = new WebBrowser { Dock = DockStyle.Fill, ObjectForScripting = new Host(), ScriptErrorsSuppressed = true };
        f.Controls.Add(web); f.Show(); bool done = false; web.DocumentCompleted += (s, e) => { Console.WriteLine("  DocumentCompleted " + (e.Url.IsFile ? "the file" : e.Url.ToString()) + " " + web.ReadyState + " " + web.IsBusy); done = true; };
        string file = System.IO.Path.Combine(System.IO.Path.GetTempPath(), "nisse-loaded.html");
        foreach (var mode in new[] { "7", "9", "11" }) foreach (var way in new[] { "text", "file" })
        {
            Console.WriteLine(mode + " " + way); done = false; string t = "<!DOCTYPE html><html><head><meta http-equiv='X-UA-Compatible' content='IE=" + mode + "'></head><body onload=\"external.Say('body onload ' + document.readyState)\"><script>document.onreadystatechange = function() { if (document.readyState == 'complete') external.Say('ready state ' + document.readyState); }; if (window.addEventListener) window.addEventListener('load', function() { external.Say('load listener'); }); else window.attachEvent('onload', function() { external.Say('load listener'); });</script></body></html>";
            if (way == "text") web.DocumentText = t; else { System.IO.File.WriteAllText(file, t); web.Navigate(file); }
            var end = DateTime.Now.AddSeconds(20); while (!done && DateTime.Now < end) { Application.DoEvents(); System.Threading.Thread.Sleep(5); } end = DateTime.Now.AddMilliseconds(300); while (DateTime.Now < end) Application.DoEvents();
        }
        System.IO.File.Delete(file);
    }
}
