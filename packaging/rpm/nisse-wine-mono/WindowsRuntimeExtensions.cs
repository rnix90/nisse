// SPDX-License-Identifier: MIT
// System.Runtime.WindowsRuntime, a library of .NET that Wine Mono lacks: it lets a .NET program wait for the work of a Windows Runtime object, with "await" or as a Task (nisse, ledger N-927p).
// From Microsoft's public documentation; only what a tested program refers to. The types it waits for are in Windows.cs.
using System.Reflection;
using System.Runtime.CompilerServices;
using System.Threading;
using System.Threading.Tasks;
using Windows.Foundation;

[assembly: AssemblyVersion("4.0.0.0")]
[assembly: AssemblyTitle("System.Runtime.WindowsRuntime.dll")]

namespace System
{
    public static class WindowsRuntimeSystemExtensions
    {
        // How the work ended goes into the task
        static void Finish<T>(TaskCompletionSource<T> task, IAsyncInfo info, AsyncStatus status, Func<T> results)
        {
            if (status == AsyncStatus.Canceled) { task.TrySetCanceled(); return; }
            try
            {
                if (status == AsyncStatus.Error) task.TrySetException(info.ErrorCode);
                else task.TrySetResult(results());
            }
            catch (Exception e) { task.TrySetException(e); }
        }
        static void WatchCancel(IAsyncInfo info, CancellationToken cancel) { if (cancel.CanBeCanceled) cancel.Register(info.Cancel); }

        public static Task<TResult> AsTask<TResult>(this IAsyncOperation<TResult> source) { return AsTask(source, CancellationToken.None); }
        public static Task<TResult> AsTask<TResult>(this IAsyncOperation<TResult> source, CancellationToken cancellationToken)
        {
            if (source == null) throw new ArgumentNullException("source");
            var task = new TaskCompletionSource<TResult>();
            source.Completed = (info, status) => Finish(task, info, status, info.GetResults);
            WatchCancel(source, cancellationToken);
            return task.Task;
        }
        public static TaskAwaiter<TResult> GetAwaiter<TResult>(this IAsyncOperation<TResult> source) { return AsTask(source).GetAwaiter(); }

        public static Task<TResult> AsTask<TResult, TProgress>(this IAsyncOperationWithProgress<TResult, TProgress> source) { return AsTask(source, CancellationToken.None, null); }
        public static Task<TResult> AsTask<TResult, TProgress>(this IAsyncOperationWithProgress<TResult, TProgress> source, CancellationToken cancellationToken) { return AsTask(source, cancellationToken, null); }
        public static Task<TResult> AsTask<TResult, TProgress>(this IAsyncOperationWithProgress<TResult, TProgress> source, IProgress<TProgress> progress) { return AsTask(source, CancellationToken.None, progress); }
        public static Task<TResult> AsTask<TResult, TProgress>(this IAsyncOperationWithProgress<TResult, TProgress> source, CancellationToken cancellationToken, IProgress<TProgress> progress)
        {
            if (source == null) throw new ArgumentNullException("source");
            var task = new TaskCompletionSource<TResult>();
            if (progress != null) source.Progress = (info, value) => progress.Report(value);
            source.Completed = (info, status) => Finish(task, info, status, info.GetResults);
            WatchCancel(source, cancellationToken);
            return task.Task;
        }
        public static TaskAwaiter<TResult> GetAwaiter<TResult, TProgress>(this IAsyncOperationWithProgress<TResult, TProgress> source) { return AsTask(source).GetAwaiter(); }
    }
}
