// What Microsoft's WCF and its library for identities expect beside themselves (nisse, N-927t): where errors are made and told. Traces are off, as in Microsoft's WCF for newer versions of .NET.
// SPDX-License-Identifier: MIT
using System;
using System.Diagnostics;
using System.Runtime;
using System.Runtime.Diagnostics;
using System.Security.Cryptography;
using System.Security.Cryptography.X509Certificates;
using System.ServiceModel.Diagnostics;

[assembly: System.Reflection.AssemblyVersion ("4.0.0.0")]
[assembly: System.Reflection.AssemblyFileVersion ("4.8.3761.0")]
[assembly: System.Reflection.AssemblyInformationalVersion ("4.8.3761.0")]
[assembly: System.Runtime.CompilerServices.RuntimeCompatibility (WrapNonExceptionThrows = true)]
#if IDENTITY
[assembly: System.Runtime.CompilerServices.InternalsVisibleTo ("System.ServiceModel, PublicKey=00000000000000000400000000000000")]
#endif

#if !SIBLING
namespace System
{
	static class FxTrace
	{
		static EtwDiagnosticTrace trace;
		static ExceptionTrace exception;
		internal static EtwDiagnosticTrace Trace { get { return trace ?? (trace = new EtwDiagnosticTrace ("System.ServiceModel", Guid.Empty)); } }
		internal static ExceptionTrace Exception { get { return exception ?? (exception = new ExceptionTrace ("System.ServiceModel 4.0.0.0", Trace)); } }
		internal static bool ShouldTraceCritical { get { return false; } }
		internal static bool ShouldTraceError { get { return false; } }
		internal static bool ShouldTraceWarning { get { return false; } }
		internal static bool ShouldTraceInformation { get { return false; } }
		internal static bool ShouldTraceVerbose { get { return false; } }
		internal static bool ShouldTraceInformationToTraceSource { get { return false; } }
		internal static bool ShouldTraceWarningToTraceSource { get { return false; } }
		internal static bool ShouldTraceErrorToTraceSource { get { return false; } }
		internal static bool ShouldTraceVerboseToTraceSource { get { return false; } }
		internal static bool IsEventEnabled (int index) { return false; }
		internal static void UpdateEventDefinitions (EventDescriptor[] descriptors, ushort[] events) { }
	}
}

#if IDENTITY
namespace System.IdentityModel
#else
namespace System.ServiceModel
#endif
{
	static partial class DiagnosticUtility
	{
		internal const string EventSourceName = "System.ServiceModel 4.0.0.0", DefaultTraceListenerName = "Default";
		static readonly object theLock = new object ();
		static ExceptionUtility exceptionUtility;
		static Utility utility;

		internal static ExceptionUtility ExceptionUtility {
			get {
				if (exceptionUtility == null)
					lock (theLock) { if (exceptionUtility == null) exceptionUtility = new ExceptionUtility ("System.ServiceModel", EventSourceName, null, FxTrace.Exception); }
				return exceptionUtility;
			}
		}
		internal static Utility Utility { get { return utility ?? (utility = new Utility (ExceptionUtility)); } }
		internal static LegacyDiagnosticTrace DiagnosticTrace { get { return null; } }
		internal static System.Runtime.Diagnostics.EventLogger EventLog { get { return new System.Runtime.Diagnostics.EventLogger (EventSourceName, null); } }
		internal static System.Runtime.Diagnostics.EventLogger UnsafeEventLog { get { return EventLog; } }
		internal static SourceLevels Level { get { return SourceLevels.Off; } set { } }
		internal static bool ShouldUseActivity { get { return false; } set { } }
		internal static bool TracingEnabled { get { return false; } set { } }
		internal static bool ShouldTraceCritical { get { return false; } }
		internal static bool ShouldTraceError { get { return false; } }
		internal static bool ShouldTraceWarning { get { return false; } }
		internal static bool ShouldTraceInformation { get { return false; } }
		internal static bool ShouldTraceVerbose { get { return false; } }
		internal static bool ShouldTrace (TraceEventType type) { return false; }
		internal static void TraceHandledException (Exception exception, TraceEventType type) { }
		[Conditional ("DEBUG")] internal static void DebugAssert (bool condition, string message) { }
		[Conditional ("DEBUG")] internal static void DebugAssert (string message) { }
		internal static Exception FailFast (string message) { Environment.FailFast (message); return null; }
		internal static void InvokeFinalHandler (Exception exception) { Environment.FailFast (exception.ToString (), exception); }
	}
}

namespace System.Security.Cryptography.X509Certificates
{
	static class CngLightup
	{
		internal static RSA GetRSAPrivateKey (X509Certificate2 c) { return RSACertificateExtensions.GetRSAPrivateKey (c); }
		internal static RSA GetRSAPublicKey (X509Certificate2 c) { return RSACertificateExtensions.GetRSAPublicKey (c); }
		internal static ECDsa GetECDsaPrivateKey (X509Certificate2 c) { return ECDsaCertificateExtensions.GetECDsaPrivateKey (c); }
		internal static byte[] OaepSha1Encrypt (RSA rsa, byte[] data) { return rsa.Encrypt (data, RSAEncryptionPadding.OaepSHA1); }
		internal static byte[] OaepSha1Decrypt (RSA rsa, byte[] data) { return rsa.Decrypt (data, RSAEncryptionPadding.OaepSHA1); }
		internal static DSA GetDSAPrivateKey (X509Certificate2 c) { return c.PrivateKey as DSA; }
		internal static DSA GetDSAPublicKey (X509Certificate2 c) { return c.PublicKey.Key as DSA; }
	}
}

#if !IDENTITY
// Transactions between computers by WS-AtomicTransaction need Microsoft.Transactions.Bridge, which is not open
namespace Microsoft.Transactions.Wsat.Messaging { }

namespace System.Runtime
{
	static class SRCore { internal const string AsyncTransactionException = "A transaction of an asynchronous operation failed."; }
}

namespace System.ServiceModel
{
	// nobody is told what services a computer runs
	static class TelemetryTraceLogging { internal static void LogSeriveKPIData (System.ServiceModel.Description.ServiceDescription description) { } }

	static class ServiceModelInstallStrings
	{
		internal const string WinFXRegistryKey = @"SOFTWARE\Microsoft\NET Framework Setup\NDP\v3.0\Setup\Windows Communication Foundation", RuntimeInstallPathName = "RuntimeInstallPath";
	}
}

// What went right and wrong is not written into the event log for security; a program that asks for that log is told so
namespace System.ServiceModel.Security
{
	static class SecurityAuditHelper
	{
		internal static bool IsSecurityAuditSupported { get { return false; } }
		internal static void WriteSecurityNegotiationSuccessEvent (AuditLogLocation log, params object[] what) { }
		internal static void WriteSecurityNegotiationFailureEvent (AuditLogLocation log, params object[] what) { }
		internal static void WriteMessageAuthenticationSuccessEvent (AuditLogLocation log, params object[] what) { }
		internal static void WriteMessageAuthenticationFailureEvent (AuditLogLocation log, params object[] what) { }
		internal static void WriteTransportAuthenticationSuccessEvent (AuditLogLocation log, params object[] what) { }
		internal static void WriteTransportAuthenticationFailureEvent (AuditLogLocation log, params object[] what) { }
		internal static void WriteServiceAuthorizationSuccessEvent (AuditLogLocation log, params object[] what) { }
		internal static void WriteServiceAuthorizationFailureEvent (AuditLogLocation log, params object[] what) { }
		internal static void WriteImpersonationSuccessEvent (AuditLogLocation log, params object[] what) { }
		internal static void WriteImpersonationFailureEvent (AuditLogLocation log, params object[] what) { }
	}
}

namespace System.ServiceModel.Transactions
{
	using System.ServiceModel.Channels;
	using System.Transactions;
	using System.Xml;

	class WsatTransactionFormatter : TransactionFormatter
	{
		static Exception No () { return new NotSupportedException ("WS-AtomicTransaction is not supported."); }
		public override MessageHeader EmptyTransactionHeader { get { throw No (); } }
		public override void WriteTransaction (Transaction transaction, Message message) { throw No (); }
		public override TransactionInfo ReadTransaction (Message message) { throw No (); }
	}
	class WsatTransactionFormatter10 : WsatTransactionFormatter { }
	class WsatTransactionFormatter11 : WsatTransactionFormatter { }
}
#endif
#endif
