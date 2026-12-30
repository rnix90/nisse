// What a script reads and sets on a textarea and an input of the old web control (N-927p). Windows' answers: fields.windows.
using System; using System.Drawing; using System.Windows.Forms; using System.Runtime.InteropServices;
public static class P
{
    [ComVisible(true)] public class Host { public void Say(string s) { Console.WriteLine(s); } }
    const string Script = @"
var box = document.getElementById('x'), show = function(v) { return typeof v + ' ' + (typeof v == 'function' ? '' : v); };
var Do = function(w, f) { var r; try { r = show(f()); } catch (e) { r = 'throws ' + (e.number & 0xffff); } external.Say('  ' + w + ': ' + r); };
var put = function(n, name, values) { Do(name, function() { return n[name]; }); for (var i = 0; i < values.length; i++) (function(v) { Do(name + ' = ' + show(v), function() { n[name] = v; return n[name]; }); })(values[i]); };
window.onload = function() {
 external.Say('mode ' + document.documentMode);
 var tags = ['textarea', 'input'];
 for (var k = 0; k < 2; k++) { var n = document.createElement(tags[k]); box.innerHTML = ''; box.appendChild(n); external.Say(' ' + tags[k]);
  put(n, 'name', ['who', '']); put(n, 'defaultValue', ['first']); Do('value after it', function() { return n.value; }); put(n, 'value', ['second']); Do('defaultValue after it', function() { return n.defaultValue; });
  put(n, 'disabled', [true, false]); put(n, 'readOnly', [true, false]);
  Do('select()', function() { return n.select(); });
  put(n, 'onchange', [function() { }, null]); put(n, 'onselect', [function() { }, null]);
  if (!k) { put(n, 'rows', [5, 1]); put(n, 'cols', [40, 1]); put(n, 'wrap', ['off', 'hard', 'soft']); }
  Do('type', function() { return n.type; });
 }
 box.innerHTML = '<textarea name=a rows=7 cols=33 wrap=off onchange=""1"" onselect=""2"">given</textarea>'; n = box.firstChild; external.Say(' given in the page');
 var names = ['name', 'rows', 'cols', 'wrap', 'value', 'defaultValue', 'onchange', 'onselect']; for (k = 0; k < names.length; k++) put(n, names[k], []);
};";
    [STAThread] static void Main()
    {
        var f = new Form { StartPosition = FormStartPosition.Manual, Location = new Point(20, 20), Size = new Size(200, 100), FormBorderStyle = FormBorderStyle.None, ShowInTaskbar = false };
        var web = new WebBrowser { Dock = DockStyle.Fill, ObjectForScripting = new Host(), ScriptErrorsSuppressed = true };
        f.Controls.Add(web); f.Show();
        foreach (var mode in new[] { "7", "9", "11" })
        {
            bool done = false; WebBrowserDocumentCompletedEventHandler h = (s, e) => done = true; web.DocumentCompleted += h;
            web.DocumentText = "<!DOCTYPE html><html><head><meta http-equiv='X-UA-Compatible' content='IE=" + mode + "'></head><body><div id=x></div><script>" + Script + "</script></body></html>";
            var end = DateTime.Now.AddSeconds(20); while (!done && DateTime.Now < end) { Application.DoEvents(); System.Threading.Thread.Sleep(5); }
            end = DateTime.Now.AddMilliseconds(300); while (DateTime.Now < end) Application.DoEvents();
            web.DocumentCompleted -= h;
        }
    }
}
