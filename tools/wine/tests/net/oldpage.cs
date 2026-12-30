// oldpage.cs: what a page finds in the old web control (Internet Explorer) that editors and jQuery use: what the commands are (N-927p). Needs a display and Gecko.
// The answers of Windows are in oldpage.windows.
// nisse's own test; SPDX-License-Identifier: LGPL-2.1-or-later
using System; using System.Drawing; using System.Windows.Forms; using System.Runtime.InteropServices;
public static class P
{
    [ComVisible(true)] public class Host { public void Say(string s) { Console.WriteLine(s); } }
    [STAThread] static void Main()
    {
        const string commands = "2D-Position,AbsolutePosition,AutoUrlDetect,BackColor,Bold,ClearAuthenticationCache,Copy,CreateBookmark,CreateLink,Cut,Delete,DefaultParagraphSeparator,ExecCommandShowHelp,FontName,FontSize,ForeColor,FormatBlock,ForwardDelete,Indent,InsertBR,InsertButton,InsertFieldset,InsertHorizontalRule,InsertHTML,InsertIFrame,InsertImage,InsertInputButton,InsertInputCheckbox,InsertInputText,InsertMarquee,InsertOrderedList,InsertParagraph,InsertSelectDropdown,InsertTextArea,InsertText,InsertUnorderedList,Italic,JustifyCenter,JustifyFull,JustifyLeft,JustifyNone,JustifyRight,LiveResize,MultipleSelection,Open,Outdent,Overwrite,Paste,Print,Redo,Refresh,RemoveFormat,SaveAs,SelectAll,StrikeThrough,StyleWithCSS,Subscript,Superscript,Underline,Undo,Unlink,Unselect,cut,COPY,undo,nothing,,heading,contentReadOnly,ms-beginUndoUnit,ms-endUndoUnit,ms-clearUndoStack,enableObjectResizing,hiliteColor,ScriptComplete,BlockDirLTR,Stop,PlayImage,SizeToControl,Properties,Find";
        using (var f = new Form { StartPosition = FormStartPosition.Manual, Location = new Point(20, 20), Size = new Size(200, 100), FormBorderStyle = FormBorderStyle.None, ShowInTaskbar = false })
        {
            var web = new WebBrowser { Dock = DockStyle.Fill, ObjectForScripting = new Host() }; f.Controls.Add(web); f.Show(); web.ScriptErrorsSuppressed = true;
            foreach (var mode in new[] { "7", "8", "9", "11" })
            {
                bool done = false; WebBrowserDocumentCompletedEventHandler h = (s, e) => done = true; web.DocumentCompleted += h;
                web.DocumentText = "<!DOCTYPE html><html><head><meta http-equiv='X-UA-Compatible' content='IE=" + mode + "'></head><body>text<script>window.onload = function() { external.Say('mode ' + document.documentMode); var c = '" + commands + "'.split(','), r = {}; for (var i = 0; i < c.length; i++) { var s = ''; try { s += document.queryCommandSupported(c[i]); } catch (e) { s += 'throws ' + (e.number & 0xffff); } try { s += ' ' + document.queryCommandEnabled(c[i]); } catch (e) { s += ' throws ' + (e.number & 0xffff); } (r[s] = r[s] || []).push(c[i] || '(empty)'); } for (var k in r) external.Say('  ' + k + ': ' + r[k].join(' ')); };</script></body></html>";
                var end = DateTime.Now.AddSeconds(20); while (!done && DateTime.Now < end) { Application.DoEvents(); System.Threading.Thread.Sleep(5); } end = DateTime.Now.AddMilliseconds(300); while (DateTime.Now < end) Application.DoEvents(); web.DocumentCompleted -= h;
            }
        }
    }
}
