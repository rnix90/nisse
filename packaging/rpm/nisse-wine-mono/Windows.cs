// SPDX-License-Identifier: MIT
// The Windows Runtime types that .NET programs refer to (nisse, ledger N-927p). On Windows .NET reads their descriptions from the system's .winmd files and makes the calls itself; Mono can do neither.
// So here they are an ordinary .NET library, to which Mono sends every reference marked "Windows Runtime" (patch 0002), whatever library name the program has for it: .NET too goes by the type's name there.
//
// Only what a tested program refers to is here, in the shapes of Microsoft's public documentation. What can be answered truthfully without Windows is: there are no Windows packages, a link opens in
// the browser, a file has its path. What cannot says "class not registered", which programs know from Windows versions that lack the class. An event is a pair of functions that hand out a token, as
// in the Windows Runtime. A type that is not here is a TypeLoadException in the function that uses it.
using System;
using System.Collections.Generic;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.WindowsRuntime;
using Windows.Foundation;

[assembly: AssemblyVersion("10.0.0.0")]
[assembly: AssemblyTitle("Windows Runtime types for .NET programs in nisse's Wine")]

namespace Nisse
{
    static class Lacks
    {
        // REGDB_E_CLASSNOTREG
        internal static Exception Class(string name) { return new COMException("Class not registered (" + name + ")", unchecked((int)0x80040154)); }
    }

    // What Windows says to a program that did not come in a package: APPMODEL_ERROR_NO_PACKAGE
    sealed class NoPackageException : InvalidOperationException
    {
        internal NoPackageException() : base("The process has no package identity.") { HResult = unchecked((int)0x80073D54); }
    }

    // Work that is done, or has failed, by the time the program gets to see it
    abstract class Done : IAsyncInfo
    {
        static int last;
        readonly uint id = (uint)System.Threading.Interlocked.Increment(ref last);
        internal Exception error;
        public uint Id { get { return id; } }
        public AsyncStatus Status { get { return error == null ? AsyncStatus.Completed : AsyncStatus.Error; } }
        public Exception ErrorCode { get { return error; } }
        public void Cancel() { }
        public void Close() { }
        protected void Check() { if (error != null) throw error; }
    }
    sealed class Done<T> : Done, IAsyncOperation<T>
    {
        readonly T result;
        AsyncOperationCompletedHandler<T> completed;
        internal Done(T result) { this.result = result; }
        internal Done(Exception why) { error = why; }
        public AsyncOperationCompletedHandler<T> Completed { get { return completed; } set { completed = value; if (value != null) value(this, Status); } }
        public T GetResults() { Check(); return result; }
    }
    sealed class Done<T, P> : Done, IAsyncOperationWithProgress<T, P>
    {
        readonly T result;
        AsyncOperationWithProgressCompletedHandler<T, P> completed;
        internal Done(T result) { this.result = result; }
        internal Done(Exception why) { error = why; }
        public AsyncOperationProgressHandler<T, P> Progress { get; set; }
        public AsyncOperationWithProgressCompletedHandler<T, P> Completed { get { return completed; } set { completed = value; if (value != null) value(this, Status); } }
        public T GetResults() { Check(); return result; }
    }
}

namespace Windows.Foundation
{
    public enum AsyncStatus { Started, Completed, Canceled, Error }
    public interface IAsyncInfo
    {
        uint Id { get; }
        AsyncStatus Status { get; }
        Exception ErrorCode { get; }
        void Cancel();
        void Close();
    }
    public delegate void AsyncOperationCompletedHandler<TResult>(IAsyncOperation<TResult> asyncInfo, AsyncStatus asyncStatus);
    public interface IAsyncOperation<TResult> : IAsyncInfo
    {
        AsyncOperationCompletedHandler<TResult> Completed { get; set; }
        TResult GetResults();
    }
    public delegate void AsyncOperationProgressHandler<TResult, TProgress>(IAsyncOperationWithProgress<TResult, TProgress> asyncInfo, TProgress progressInfo);
    public delegate void AsyncOperationWithProgressCompletedHandler<TResult, TProgress>(IAsyncOperationWithProgress<TResult, TProgress> asyncInfo, AsyncStatus asyncStatus);
    public interface IAsyncOperationWithProgress<TResult, TProgress> : IAsyncInfo
    {
        AsyncOperationProgressHandler<TResult, TProgress> Progress { get; set; }
        AsyncOperationWithProgressCompletedHandler<TResult, TProgress> Completed { get; set; }
        TResult GetResults();
    }
    public delegate void TypedEventHandler<TSender, TResult>(TSender sender, TResult args);
}

namespace Windows.Foundation.Metadata
{
    // "Does this Windows have ...?", which programs ask before they use something newer. Nothing here is more than a shape or a plain answer, so: no
    public static class ApiInformation
    {
        public static bool IsTypePresent(string typeName) { return false; }
        public static bool IsMethodPresent(string typeName, string methodName) { return false; }
        public static bool IsMethodPresent(string typeName, string methodName, uint inputParameterCount) { return false; }
    }
}

namespace Windows.Storage
{
    public sealed class StorageFile
    {
        readonly string path;
        StorageFile(string path) { this.path = path; }
        public string Path { get { return path; } }
        public string Name { get { return global::System.IO.Path.GetFileName(path); } }
        public FileProperties.StorageItemContentProperties Properties { get { return new FileProperties.StorageItemContentProperties(); } }
        public static IAsyncOperation<StorageFile> GetFileFromPathAsync(string path)
        {
            if (path == null) throw new ArgumentNullException("path");
            if (!File.Exists(path)) return new Nisse.Done<StorageFile>(new FileNotFoundException("The system cannot find the file specified.", path));
            return new Nisse.Done<StorageFile>(new StorageFile(path));
        }
    }
}

namespace Windows.Storage.FileProperties
{
    public sealed class StorageItemContentProperties
    {
        internal StorageItemContentProperties() { }
        // the names asked for, each without a value: what Windows gives for a property that a file does not have
        public IAsyncOperation<IDictionary<string, object>> RetrievePropertiesAsync(IEnumerable<string> propertiesToRetrieve)
        {
            var found = new Dictionary<string, object>();
            if (propertiesToRetrieve != null) foreach (string name in propertiesToRetrieve) found[name] = null;
            return new Nisse.Done<IDictionary<string, object>>(found);
        }
    }
}

namespace Windows.System
{
    public sealed class LauncherOptions
    {
        public string TargetApplicationPackageFamilyName { get; set; }
    }
    public static class Launcher
    {
        public static IAsyncOperation<bool> LaunchUriAsync(Uri uri) { return LaunchUriAsync(uri, null); }
        public static IAsyncOperation<bool> LaunchUriAsync(Uri uri, LauncherOptions options)
        {
            if (uri == null) throw new ArgumentNullException("uri");
            // only for a program from a Windows package, and there are none
            if (options != null && !string.IsNullOrEmpty(options.TargetApplicationPackageFamilyName)) return new Nisse.Done<bool>(false);
            try { using (global::System.Diagnostics.Process.Start(uri.AbsoluteUri)) { } return new Nisse.Done<bool>(true); }
            catch (global::System.ComponentModel.Win32Exception) { return new Nisse.Done<bool>(false); }
        }
    }
    public sealed class DispatcherQueue
    {
        DispatcherQueue() { }
        // a thread that nobody gave such a queue has none
        public static DispatcherQueue GetForCurrentThread() { return null; }
    }
}

namespace Windows.ApplicationModel
{
    public struct PackageVersion { public ushort Major, Minor, Build, Revision; }
    public sealed class PackageId
    {
        internal PackageId() { }
        public string Name { get { return ""; } }
        public string FullName { get { return ""; } }
        public string FamilyName { get { return ""; } }
        public PackageVersion Version { get { return new PackageVersion(); } }
    }
    public sealed class Package
    {
        internal Package() { }
        public static Package Current { get { throw new Nisse.NoPackageException(); } }
        public PackageId Id { get { return new PackageId(); } }
        public bool IsFramework { get { return false; } }
        public bool IsResourcePackage { get { return false; } }
    }
}

namespace Windows.ApplicationModel.DataTransfer
{
    public static class SharedStorageAccessManager
    {
        public static IAsyncOperation<Windows.Storage.StorageFile> RedeemTokenForFileAsync(string token)
        { throw Nisse.Lacks.Class("Windows.ApplicationModel.DataTransfer.SharedStorageAccessManager"); }
    }
}

namespace Windows.Management.Deployment
{
    [Flags]
    public enum DeploymentOptions : uint
    {
        None = 0, ForceApplicationShutdown = 1, DevelopmentMode = 2, InstallAllResources = 32, ForceTargetApplicationShutdown = 64, RequiredContentGroupOnly = 256, ForceUpdateFromAnyVersion = 262144
    }
    public enum DeploymentProgressState { Queued, Processing }
    // the lower case is Microsoft's
    public struct DeploymentProgress { public DeploymentProgressState state; public uint percentage; }
    public sealed class DeploymentResult
    {
        internal DeploymentResult() { }
        public string ErrorText { get { return ""; } }
        public Guid ActivityId { get { return Guid.Empty; } }
        public Exception ExtendedErrorCode { get { return null; } }
    }
    public sealed class PackageManager
    {
        static IAsyncOperationWithProgress<DeploymentResult, DeploymentProgress> No()
        { return new Nisse.Done<DeploymentResult, DeploymentProgress>(Nisse.Lacks.Class("Windows.Management.Deployment")); }
        static readonly Windows.ApplicationModel.Package[] none = new Windows.ApplicationModel.Package[0];
        public IAsyncOperationWithProgress<DeploymentResult, DeploymentProgress> AddPackageAsync(Uri packageUri, IEnumerable<Uri> dependencyPackageUris, DeploymentOptions deploymentOptions) { return No(); }
        public IAsyncOperationWithProgress<DeploymentResult, DeploymentProgress> RemovePackageAsync(string packageFullName) { return No(); }
        public IEnumerable<Windows.ApplicationModel.Package> FindPackagesForUser(string userSecurityId) { return none; }
        public IEnumerable<Windows.ApplicationModel.Package> FindPackagesForUser(string userSecurityId, string packageFamilyName) { return none; }
        public IEnumerable<Windows.ApplicationModel.Package> FindPackagesForUser(string userSecurityId, string packageName, string packagePublisher) { return none; }
    }
}

namespace Windows.Graphics
{
    public struct SizeInt32 { public int Width; public int Height; }
}

namespace Windows.Graphics.DirectX
{
    public enum DirectXPixelFormat { Unknown = 0, R16G16B16A16Float = 10, R8G8B8A8UIntNormalized = 28, B8G8R8A8UIntNormalized = 87 }
}

namespace Windows.Graphics.DirectX.Direct3D11
{
    public interface IDirect3DDevice : IDisposable { void Trim(); }
    public interface IDirect3DSurface : IDisposable { }
}

namespace Windows.UI.Composition
{
    public class CompositionObject : IDisposable { internal CompositionObject() { } public void Dispose() { } }
    public class Visual : CompositionObject { internal Visual() { } }
    public class ContainerVisual : Visual { internal ContainerVisual() { } }
    public sealed class Compositor : IDisposable
    {
        public Compositor() { throw Nisse.Lacks.Class("Windows.UI.Composition.Compositor"); }
        public ContainerVisual CreateContainerVisual() { return null; }
        public void Dispose() { }
    }
}

// Taking pictures of the screen. IsSupported says no; the rest cannot be reached
namespace Windows.Graphics.Capture
{
    using Windows.Graphics.DirectX;
    using Windows.Graphics.DirectX.Direct3D11;

    public sealed class GraphicsCaptureItem
    {
        GraphicsCaptureItem() { }
        public static GraphicsCaptureItem CreateFromVisual(Windows.UI.Composition.Visual visual) { throw Nisse.Lacks.Class("Windows.Graphics.Capture.GraphicsCaptureItem"); }
    }
    public sealed class GraphicsCaptureSession : IDisposable
    {
        GraphicsCaptureSession() { }
        public static bool IsSupported() { return false; }
        public void StartCapture() { }
        public void Dispose() { }
    }
    public sealed class Direct3D11CaptureFrame : IDisposable
    {
        Direct3D11CaptureFrame() { }
        public SizeInt32 ContentSize { get { return new SizeInt32(); } }
        public IDirect3DSurface Surface { get { return null; } }
        public void Dispose() { }
    }
    public sealed class Direct3D11CaptureFramePool : IDisposable
    {
        Direct3D11CaptureFramePool() { }
        public static Direct3D11CaptureFramePool Create(IDirect3DDevice device, DirectXPixelFormat pixelFormat, int numberOfBuffers, SizeInt32 size)
        { throw Nisse.Lacks.Class("Windows.Graphics.Capture.Direct3D11CaptureFramePool"); }
        public GraphicsCaptureSession CreateCaptureSession(GraphicsCaptureItem item) { return null; }
        public void Recreate(IDirect3DDevice device, DirectXPixelFormat pixelFormat, int numberOfBuffers, SizeInt32 size) { }
        public Direct3D11CaptureFrame TryGetNextFrame() { return null; }
        public EventRegistrationToken add_FrameArrived(TypedEventHandler<Direct3D11CaptureFramePool, object> handler) { return new EventRegistrationToken(); }
        public void remove_FrameArrived(EventRegistrationToken token) { }
        public void Dispose() { }
    }
}
