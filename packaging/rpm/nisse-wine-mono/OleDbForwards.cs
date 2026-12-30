// SPDX-License-Identifier: MIT
// The OLE DB classes are in System.Data.OleDb.dll, the library Microsoft published for newer versions of .NET (nisse, N-927p)
using System.Data.OleDb;
using System.Runtime.CompilerServices;

[assembly: TypeForwardedTo (typeof (OleDbCommand))]
[assembly: TypeForwardedTo (typeof (OleDbCommandBuilder))]
[assembly: TypeForwardedTo (typeof (OleDbConnection))]
[assembly: TypeForwardedTo (typeof (OleDbConnectionStringBuilder))]
[assembly: TypeForwardedTo (typeof (OleDbDataAdapter))]
[assembly: TypeForwardedTo (typeof (OleDbDataReader))]
[assembly: TypeForwardedTo (typeof (OleDbEnumerator))]
[assembly: TypeForwardedTo (typeof (OleDbError))]
[assembly: TypeForwardedTo (typeof (OleDbErrorCollection))]
[assembly: TypeForwardedTo (typeof (OleDbException))]
[assembly: TypeForwardedTo (typeof (OleDbFactory))]
[assembly: TypeForwardedTo (typeof (OleDbInfoMessageEventArgs))]
[assembly: TypeForwardedTo (typeof (OleDbInfoMessageEventHandler))]
[assembly: TypeForwardedTo (typeof (OleDbLiteral))]
[assembly: TypeForwardedTo (typeof (OleDbMetaDataCollectionNames))]
[assembly: TypeForwardedTo (typeof (OleDbMetaDataColumnNames))]
[assembly: TypeForwardedTo (typeof (OleDbParameter))]
[assembly: TypeForwardedTo (typeof (OleDbParameterCollection))]
[assembly: TypeForwardedTo (typeof (OleDbRowUpdatedEventArgs))]
[assembly: TypeForwardedTo (typeof (OleDbRowUpdatedEventHandler))]
[assembly: TypeForwardedTo (typeof (OleDbRowUpdatingEventArgs))]
[assembly: TypeForwardedTo (typeof (OleDbRowUpdatingEventHandler))]
[assembly: TypeForwardedTo (typeof (OleDbSchemaGuid))]
[assembly: TypeForwardedTo (typeof (OleDbTransaction))]
[assembly: TypeForwardedTo (typeof (OleDbType))]

namespace System.Data.OleDb
{
	// what OleDbPermission, which stays here, is made from; the one of the library is not to be seen from outside
	internal sealed class OleDbConnectionString : System.Data.Common.DbConnectionOptions
	{
		internal OleDbConnectionString (string connectionString, bool validate) : base (connectionString, null) { }
	}
}
