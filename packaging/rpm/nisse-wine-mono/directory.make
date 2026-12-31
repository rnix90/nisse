# System.DirectoryServices and .Protocols (nisse, N-927p): Microsoft's libraries for newer versions of .NET, built for this one, with which programs reach the directory of a company. Mono has most of
# both only by name. Mono's own are still built, as others of its libraries are built against them, and are replaced when all is put together. Compiled as in oledb.make
DIRECTORY_COREFX=$(SRCDIR)/directory/src
DIRECTORY_GAC=$(IMAGEDIR)/lib/mono/gac
DIRECTORY_API=$(SRCDIR)/mono/external/binary-reference-assemblies/v4.8

$(BUILDDIR)/directory/%.dll: $(SRCDIR)/directory/directory.make $(SRCDIR)/directory/directory.cs $(BUILDDIR)/mono-unix/.built
	mkdir -p $(@D)
	python3 $(SRCDIR)/oledb/oledb-texts.py $(DIRECTORY_COREFX)/$*/src/Resources/Strings.resx > $(@D)/$*.texts.cs
	MONO_PATH=$(SRCDIR_ABS)/mono/mcs/class/lib/build $(BUILDDIR)/mono-unix/runtime/mono-wrapper $(SRCDIR)/mono/external/roslyn-binaries/Microsoft.Net.Compilers/3.9.0/csc.exe -nologo -noconfig -nostdlib -target:library -unsafe -optimize -deterministic \
		-langversion:8.0 -warn:0 -publicsign -keyfile:$(SRCDIR)/mono/mcs/class/msfinal.pub -out:$@ $$(find $(DIRECTORY_COREFX)/$*/src -name '*.cs' | LC_ALL=C sort) $(SRCDIR)/directory/directory.cs $(@D)/$*.texts.cs \
		$(foreach r,mscorlib System System.Core System.Configuration System.Xml,-r:$(DIRECTORY_API)/$(r).dll)

DIRECTORY_DLLS=$(BUILDDIR)/directory/System.DirectoryServices.dll $(BUILDDIR)/directory/System.DirectoryServices.Protocols.dll

directory-image: $(DIRECTORY_DLLS) mono-image
	for n in System.DirectoryServices System.DirectoryServices.Protocols; do cp $(BUILDDIR)/directory/$$n.dll $(DIRECTORY_GAC)/$$n/4.0.0.0__b03f5f7f11d50a3a/ || exit 1; done
.PHONY: directory-image
imagedir-targets: directory-image
IMAGEDIR_BUILD_TARGETS += $(DIRECTORY_DLLS)

clean-build-directory:
	rm -rf $(BUILDDIR)/directory
.PHONY: clean-build-directory
clean-build: clean-build-directory
