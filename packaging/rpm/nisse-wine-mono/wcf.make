# WCF (nisse, N-927t): System.ServiceModel, its siblings and System.IdentityModel as Microsoft has opened them, with which programs and their services talk to each other. Mono's own could not do named pipes, sign-in
# or most of the settings. Mono's are still built, as others of its libraries are built against them, and are replaced when all is put together. Compiled as in oledb.make
WCF_BUILD=$(BUILDDIR)/wcf
WCF_GAC=$(IMAGEDIR)/lib/mono/gac
WCF_API=$(SRCDIR)/mono/external/binary-reference-assemblies/v4.8
WCF_MONO=$(SRCDIR)/mono/mcs/class/lib/net_4_x-win32
WCF_FILES=wcf-prepare.py wcf-measured.resx wcf.cs Strings.resx
WCF_CSC=MONO_PATH=$(SRCDIR_ABS)/mono/mcs/class/lib/build $(BUILDDIR)/mono-unix/runtime/mono-wrapper $(SRCDIR)/mono/external/roslyn-binaries/Microsoft.Net.Compilers/3.9.0/csc.exe -nologo -noconfig -nostdlib -target:library -unsafe -optimize -deterministic \
	-langversion:8.0 -warn:0 -publicsign
WCF_REFS=$(foreach r,mscorlib System System.Core System.Configuration System.Xml System.Xml.Linq System.Xaml System.Runtime.DurableInstancing System.Transactions System.Security System.Data System.Web System.EnterpriseServices System.Web.Services \
	System.Web.ApplicationServices System.Messaging System.ServiceProcess System.DirectoryServices System.Net.Http System.Net.Http.WebRequest System.IdentityModel.Selectors System.ServiceModel.Activation,-r:$(WCF_API)/$(r).dll) \
	$(foreach r,System.ServiceModel.Internals SMDiagnostics System.Runtime.Serialization System.Web.Extensions,-r:$(WCF_MONO)/$(r).dll)
WCF_SIBLINGS=Discovery Routing Web
WCF_SOURCES=$$(find $(WCF_BUILD)/src/$(1) -name '*.cs' | LC_ALL=C sort)

$(WCF_BUILD)/.built: $(addprefix $(SRCDIR)/wcf/,$(WCF_FILES) wcf.make) $(BUILDDIR)/mono-unix/.built $(BUILDDIR)/mono-unix/.built-win32
	mkdir -p $(@D)
	python3 $(SRCDIR)/wcf/wcf-prepare.py $(SRCDIR)/mono/mcs/class/referencesource $(WCF_BUILD)/src $(SRCDIR)/wcf/wcf-measured.resx $(SRCDIR)/wcf/Strings.resx
	$(WCF_CSC) -d:IDENTITY -keyfile:$(SRCDIR)/mono/mcs/class/ecma.pub -out:$(@D)/System.IdentityModel.dll $(call WCF_SOURCES,System.IdentityModel) $(SRCDIR)/wcf/wcf.cs $(WCF_REFS)
	$(WCF_CSC) -keyfile:$(SRCDIR)/mono/mcs/class/ecma.pub -out:$(@D)/System.ServiceModel.dll $(call WCF_SOURCES,System.ServiceModel) $(SRCDIR)/wcf/wcf.cs $(WCF_REFS) -r:$(@D)/System.IdentityModel.dll
	for n in Channels $(WCF_SIBLINGS); do c=; [ $$n = Channels ] || c=-r:$(@D)/System.ServiceModel.Channels.dll; $(WCF_CSC) -d:SIBLING -keyfile:$(SRCDIR)/mono/mcs/class/winfx.pub -out:$(@D)/System.ServiceModel.$$n.dll \
		$(call WCF_SOURCES,System.ServiceModel.$$n) $(SRCDIR)/wcf/wcf.cs $(WCF_REFS) -r:$(@D)/System.IdentityModel.dll -r:$(@D)/System.ServiceModel.dll $$c || exit 1; done
	touch $@

wcf-image: $(WCF_BUILD)/.built mono-image
	for n in System.ServiceModel System.IdentityModel; do cp $(WCF_BUILD)/$$n.dll $(WCF_GAC)/$$n/4.0.0.0__b77a5c561934e089/ || exit 1; done
	mkdir -p $(WCF_GAC)/System.ServiceModel.Channels/4.0.0.0__31bf3856ad364e35
	for n in Channels $(WCF_SIBLINGS); do cp $(WCF_BUILD)/System.ServiceModel.$$n.dll $(WCF_GAC)/System.ServiceModel.$$n/4.0.0.0__31bf3856ad364e35/ || exit 1; done
.PHONY: wcf-image
imagedir-targets: wcf-image
IMAGEDIR_BUILD_TARGETS += $(WCF_BUILD)/.built

clean-build-wcf:
	rm -rf $(WCF_BUILD)
.PHONY: clean-build-wcf
clean-build: clean-build-wcf
