// fits.cs: does a text of WPF fit into the room that it asked for (N-927p: "Installation" for "Installation complete")?
// SPDX-License-Identifier: GPL-2.0-or-later
using System; using System.Collections.Generic; using System.Globalization; using System.Windows; using System.Windows.Controls; using System.Windows.Media;
static class P
{
    static readonly string[] texts = { "Installation complete", "All selected packages were successfully installed.", "Next", "Determining licenses", "The quick brown fox jumps over the lazy dog", "WAVE To Yo. AV", "a b c d e f g h i j k l m n o p", "fi fl ffi office", "1,234.50 and 99%" };
    [STAThread] static void Main()
    {
        int not = 0, all = 0; var said = new List<string>();
        foreach (var mode in new[] { TextFormattingMode.Ideal, TextFormattingMode.Display }) foreach (bool round in new[] { false, true }) foreach (string font in new[] { "Arial", "Tahoma", "Courier New", "Segoe UI" })
        {
            if (round && mode == TextFormattingMode.Ideal) continue;   // widths are rounded down there, and on Windows many do not fit either
            int bad = 0, n = 0;
            foreach (double size in new[] { 9, 10.667, 12, 13.333, 14, 15, 17.5, 20, 24, 26.667, 31 }) foreach (string text in texts) foreach (var align in new[] { TextAlignment.Left, TextAlignment.Center, TextAlignment.Justify })
            {
                var t = new TextBlock { Text = text, TextWrapping = TextWrapping.Wrap, FontFamily = new FontFamily(font), FontSize = size, TextAlignment = align, UseLayoutRounding = round }; TextOptions.SetTextFormattingMode(t, mode);
                t.Measure(new Size(double.PositiveInfinity, double.PositiveInfinity)); Size a = t.DesiredSize; t.InvalidateMeasure(); t.Measure(new Size(a.Width, double.PositiveInfinity)); Size b = t.DesiredSize;
                n++; all++; if (b.Height > a.Height + 1) { bad++; not++; if (said.Count < 12) said.Add(string.Format(CultureInfo.InvariantCulture, "# {0} {1} {2}: \"{3}\" {4:0.####} x {5:0.####}, then {6:0.####} x {7:0.####}", mode, font, size, text, a.Width, a.Height, b.Width, b.Height)); }
            }
            Console.WriteLine("{0}{1}, {2}: {3}", mode, round ? ", rounded" : "", font, bad == 0 ? "all fit" : bad + " of " + n + " do not fit");
        }
        foreach (string s in said) Console.Error.WriteLine(s);
        // the same text again, in a formatted text
        var f = new FormattedText(texts[0], CultureInfo.InvariantCulture, FlowDirection.LeftToRight, new Typeface("Arial"), 24, Brushes.Black, 1.0); double w = f.WidthIncludingTrailingWhitespace, h = f.Height; f.MaxTextWidth = w; Console.WriteLine("a formatted text: " + (f.Height > h + 1 ? "does not fit" : "fits"));
    }
}
