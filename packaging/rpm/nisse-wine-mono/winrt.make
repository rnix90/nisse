# The Windows Runtime types for .NET programs, and the library that waits for their work (nisse, N-927p). Both go where .NET's own libraries are, so that they mean the same types
WINRT_KEY=$(SRCDIR_ABS)/mono/mcs/class/mono.snk

$(BUILDDIR)/winrt/Windows.dll: $(SRCDIR)/winrt/Windows.cs $(BUILDDIR)/mono-unix/.installed
	mkdir -p $(@D)
	$(MONO_ENV) csc $< -target:library -optimize -deterministic -keyfile:$(WINRT_KEY) -out:$@

$(BUILDDIR)/winrt/System.Runtime.WindowsRuntime.dll: $(SRCDIR)/winrt/WindowsRuntimeExtensions.cs $(BUILDDIR)/winrt/Windows.dll
	$(MONO_ENV) csc $< -target:library -optimize -deterministic -delaysign+ -keyfile:$(SRCDIR_ABS)/mono/mcs/class/ecma.pub -r:$(BUILDDIR)/winrt/Windows.dll -out:$@
	$(MONO_ENV) sn -q -R $@ $(WINRT_KEY)

IMAGEDIR_BUILD_TARGETS += $(BUILDDIR)/winrt/System.Runtime.WindowsRuntime.dll

winrt-types: $(BUILDDIR)/winrt/System.Runtime.WindowsRuntime.dll
	$(MONO_ENV) gacutil -i $(BUILDDIR)/winrt/Windows.dll -root $(IMAGEDIR)/lib
	$(MONO_ENV) gacutil -i $(BUILDDIR)/winrt/System.Runtime.WindowsRuntime.dll -root $(IMAGEDIR)/lib
.PHONY: winrt-types
imagedir-targets: winrt-types

clean-build-winrt:
	rm -rf $(BUILDDIR)/winrt
.PHONY: clean-build-winrt
clean-build: clean-build-winrt
