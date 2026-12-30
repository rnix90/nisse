// Where the caret of a field of the old web control is after a script changed its text (N-927p). Windows' answers: caret.windows.
using System; using System.Drawing; using System.Windows.Forms; using System.Runtime.InteropServices;
public static class P
{
    [ComVisible(true)] public class Host { public void Say(string s) { Console.WriteLine(s); } }
    const string Script = @"
var g = function(n) { return document.getElementById(n); }, box = g('x');
var where = function(w, i) { external.Say('  ' + w + ': ' + i.selectionStart + ' to ' + i.selectionEnd + ' of ' + i.value.length); };
var make = function(v, tag) { box.innerHTML = ''; var n = document.createElement(tag); if (v) n.value = v; box.appendChild(n); return n; };
var at = function(tag, a, b, v, w) { var n = make('abc', tag); n.focus(); n.setSelectionRange(a, b); n.value = v; where(w, n); return n; };
window.onload = function() {
 var tags = ['input', 'textarea'], n = make('', 'input');
 external.Say('mode ' + document.documentMode + ': ' + ('selectionStart' in n) + ' ' + ('setSelectionRange' in n) + ' ' + ('selectionStart' in make('', 'textarea')));
 if (!('selectionStart' in n)) return;
 for (var k = 0; k < tags.length; k++) { var tag = tags[k]; external.Say(' ' + tag);
  n = make('', tag); n.focus(); n.value = '1'; where('empty, focused, set', n); n.value = '12'; where('  a longer text', n); n.value = 'x'; where('  a shorter text', n);
  n = make('', tag); n.value = '1'; n.focus(); where('set, focused', n);
  at(tag, 0, 0, 'xyz1', 'caret at 0'); at(tag, 1, 1, 'xyz1', 'caret at 1'); at(tag, 3, 3, 'xyz1', 'caret at the end');
  at(tag, 1, 3, 'xyz1', '1 to 3 selected'); at(tag, 0, 2, 'xyz1', '0 to 2 selected'); at(tag, 1, 1, 'abc', 'the same text');
  n = at(tag, 3, 3, '', 'emptied'); n.value = 'q'; where('  then set', n);
  n = make('abc', tag); n.focus(); n.selectionStart = 1; n.selectionEnd = 2; where('by properties', n); n.select(); where('select()', n);
 }
};";
    [STAThread] static void Main()
    {
        var f = new Form { StartPosition = FormStartPosition.Manual, Location = new Point(20, 20), Size = new Size(200, 100), FormBorderStyle = FormBorderStyle.None, ShowInTaskbar = false };
        var web = new WebBrowser { Dock = DockStyle.Fill, ObjectForScripting = new Host(), ScriptErrorsSuppressed = true };
        f.Controls.Add(web); f.Show();
        foreach (var mode in new[] { "7", "8", "9", "11" })
        {
            bool done = false; WebBrowserDocumentCompletedEventHandler h = (s, e) => done = true; web.DocumentCompleted += h;
            web.DocumentText = "<!DOCTYPE html><html><head><meta http-equiv='X-UA-Compatible' content='IE=" + mode + "'></head><body><div id=x></div><script>" + Script + "</script></body></html>";
            var end = DateTime.Now.AddSeconds(20); while (!done && DateTime.Now < end) { Application.DoEvents(); System.Threading.Thread.Sleep(5); }
            end = DateTime.Now.AddMilliseconds(300); while (DateTime.Now < end) Application.DoEvents();
            web.DocumentCompleted -= h;
        }
    }
}
