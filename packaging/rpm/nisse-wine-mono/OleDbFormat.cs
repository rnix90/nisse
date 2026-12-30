// SPDX-License-Identifier: MIT
namespace System
{
    internal static partial class SR
    {
        internal static string Format(string format, params object[] args) { return args == null || args.Length == 0 ? format : string.Format(format, args); }
    }
}
