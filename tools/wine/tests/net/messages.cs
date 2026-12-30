// messages.cs: a program asks .NET for its own texts, new ResourceManager("mscorlib", ...) (N-927p). Without them it ended at once, as Power BI Desktop did when it loaded data.
// nisse's own test; SPDX-License-Identifier: LGPL-2.1-or-later
using System; using System.Collections; using System.Globalization; using System.Resources;
static class P
{
    static int failed;
    static void Is(string what, string got, string want) { Console.WriteLine((got == want ? "ok   " : "FAIL ") + what + (got == want ? "" : ": " + (got ?? "null"))); if (got != want) failed++; }
    static void Main()
    {
        var r = new ResourceManager("mscorlib", typeof(object).Assembly); var c = CultureInfo.InvariantCulture;
        Is("a text", r.GetString("Arg_ParamName_Name", c), "Parameter name: {0}"); Is("another", r.GetString("ArgumentNull_Generic", c), "Value cannot be null."); Is("with quotes", r.GetString("Arg_KeyNotFound", c), "The given key was not present in the dictionary."); Is("the first of the file", r.GetString("Word_At", c), "at"); Is("with a place for a file", r.GetString("IO.FileNotFound_FileName", c), "Could not find file '{0}'."); Is("one that is not there", r.GetString("Nothing_Like_This", c), null);
        int n = 0; bool sound = true; foreach (DictionaryEntry e in r.GetResourceSet(c, true, true)) { n++; if (!(e.Key is string) || !(e.Value is string) || r.GetString((string)e.Key, c) != (string)e.Value) sound = false; } Is("all of them", n > 2000 && sound ? "thousands" : n + " " + sound, "thousands");
        Console.WriteLine(failed == 0 ? "PASS" : "FAILED " + failed);
    }
}
