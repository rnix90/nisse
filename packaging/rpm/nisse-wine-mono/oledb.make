# System.Data.OleDb (nisse, N-927p): Microsoft's library for newer versions of .NET, built for this one. System.Data points to it, so it is made before the Windows half of the class libraries, from
# the compiler and the reference assemblies in Mono's source. Nothing of Mono is installed at that time, so the compiler runs on the class libraries Mono builds itself with (MONO_PATH)
OLEDB_SRC=$(SRCDIR)/oledb/src/System.Data.OleDb/src
OLEDB_API=$(SRCDIR)/mono/external/binary-reference-assemblies/v4.8

$(BUILDDIR)/oledb/System.Data.OleDb.dll: $(SRCDIR)/oledb/oledb.make $(SRCDIR)/oledb/OleDbFormat.cs $(BUILDDIR)/mono-unix/.built
	mkdir -p $(@D)
	python3 $(SRCDIR)/oledb/oledb-texts.py $(OLEDB_SRC)/Resources/Strings.resx > $(@D)/texts.cs
	MONO_PATH=$(SRCDIR_ABS)/mono/mcs/class/lib/build $(BUILDDIR)/mono-unix/runtime/mono-wrapper $(SRCDIR)/mono/external/roslyn-binaries/Microsoft.Net.Compilers/3.9.0/csc.exe -nologo -noconfig -nostdlib -target:library -unsafe -optimize -deterministic \
		-langversion:8.0 -warn:0 -keyfile:$(SRCDIR)/mono/mcs/class/mono.snk -out:$@ $$(find $(SRCDIR)/oledb/src -name '*.cs' | LC_ALL=C sort) $(SRCDIR)/oledb/OleDbFormat.cs $(@D)/texts.cs \
		-resource:$(OLEDB_SRC)/Resources/System.Data.OleDb.OleDbMetaData.xml,System.Data.OleDb.OleDbMetaData.xml \
		$(foreach r,mscorlib System System.Core System.Data System.Transactions System.Configuration System.Xml,-r:$(OLEDB_API)/$(r).dll)

$(BUILDDIR)/mono-unix/.built-win32: $(BUILDDIR)/oledb/System.Data.OleDb.dll

oledb-image: $(BUILDDIR)/oledb/System.Data.OleDb.dll $(BUILDDIR)/mono-unix/.installed
	$(MONO_ENV) gacutil -i $(BUILDDIR)/oledb/System.Data.OleDb.dll -root $(IMAGEDIR)/lib
.PHONY: oledb-image
imagedir-targets: oledb-image
IMAGEDIR_BUILD_TARGETS += $(BUILDDIR)/oledb/System.Data.OleDb.dll

clean-build-oledb:
	rm -rf $(BUILDDIR)/oledb
.PHONY: clean-build-oledb
clean-build: clean-build-oledb
