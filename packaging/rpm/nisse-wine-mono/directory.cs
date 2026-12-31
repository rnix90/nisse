// What the libraries of directory.make need besides their own source (nisse, N-927p): the numbers of .NET Framework, and what corefx's build adds to the texts.
// SPDX-License-Identifier: MIT
[assembly: System.Reflection.AssemblyVersion("4.0.0.0")]
[assembly: System.Reflection.AssemblyFileVersion("4.8.0.0")]
[assembly: System.Reflection.AssemblyInformationalVersion("4.8.0.0")]
[assembly: System.Resources.NeutralResourcesLanguage("en-US")]
[assembly: System.Runtime.InteropServices.ComVisible(false)]
[assembly: System.Security.AllowPartiallyTrustedCallers]
[assembly: System.Security.SecurityRules(System.Security.SecurityRuleSet.Level1, SkipVerificationInFullTrust = true)]

namespace System
{
    internal static partial class SR
    {
        internal static string Format(string text, params object[] values) => string.Format(text, values);
    }
}
