# SPDX-License-Identifier: GPL-2.0-or-later
# nisse's build of the open core of WinUI (N-927t, step 2). Which files belong to which part, and what each part sees, comes from WinUI's own CMake files; this file stands in for the
# rest of its build: the compiler is llvm-mingw, the descriptions of types come from nisse's Wine and midl3.py, and what is not open is left out and counted.
# cmake -S HERE -B OUT -G Ninja -DXAML=WORK --toolchain HERE/llvm-mingw.cmake; WORK holds win (the renamed core), winc, compat, wil and vfs2.yaml.
cmake_minimum_required(VERSION 3.31)
project(nisse-xaml LANGUAGES C CXX)
set(WINUI_REPOSITORY_ROOT ${XAML}/win)
set(WINUI_BUILD_ROOT ${CMAKE_BINARY_DIR})
set(WINUI_NATIVE_ARCH x64)
set(WINUI_BUILD_CONFIGURATIONS fre)
set(WINUI_WilRoot ${XAML}/wil)
foreach(closed WinUIDetails Ixp FrameworkUdk TestInProduction)  # not open: no folder, so that whoever needs them says so
  set(WINUI_${closed}Root ${XAML}/closed/${closed})
endforeach()
include(${XAML}/win/build/cmake/WinUINative.cmake)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

function(_winui_configure_native_target target)
  target_compile_features(${target} PRIVATE cxx_std_20)
  target_compile_definitions(${target} PRIVATE WIN64 _WIN64 _AMD64_ AMD64 _STL140_ NDEBUG RESULT_DIAGNOSTICS_LEVEL=0
    $<$<NOT:$<STREQUAL:$<TARGET_PROPERTY:WINUI_CXX_EXCEPTION_POLICY>,FULL>>:_HAS_EXCEPTIONS=0>)
  target_compile_options(${target} PRIVATE -fms-extensions -fdelayed-template-parsing -fdeclspec -mcx16 -w -ferror-limit=40 -O1
    $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>
    $<$<AND:$<COMPILE_LANGUAGE:CXX>,$<STREQUAL:$<TARGET_PROPERTY:WINUI_CXX_EXCEPTION_POLICY>,DISABLED>>:-fno-exceptions>
    $<$<COMPILE_LANGUAGE:CXX>:SHELL:-include ${XAML}/compat/nisse_first2.h> -ivfsoverlay ${XAML}/vfs2.yaml)
  target_include_directories(${target} BEFORE PRIVATE ${XAML}/compat ${XAML}/winc)
  set_target_properties(${target} PROPERTIES WINUI_CXX_EXCEPTION_POLICY DISABLED)
endfunction()
function(_winui_configure_core_target target)
endfunction()
function(winui_enable_pgo)
endfunction()

# what the build makes before it compiles: here it is ready
add_library(WinUI::NativeHeaders INTERFACE IMPORTED GLOBAL)
function(add_custom_command)
endfunction()
function(add_custom_target name)
  _add_custom_target(${name})
endfunction()
add_library(WinUI::ProductVersion INTERFACE IMPORTED GLOBAL)
target_compile_definitions(WinUI::ProductVersion INTERFACE WINUI_MAJOR_VERSION=3 WINUI_MINOR_VERSION=0 WINUI_PATCH_VERSION=0 WINUI_BUILD_VERSION=0)
foreach(closed FrameworkUdk XamlInternal XamlInternal2 IxpDispatching)
  add_library(WinUI::${closed} INTERFACE IMPORTED GLOBAL)
endforeach()

set(_winui_xcp_standalone OFF)
set(X ${XAML}/win/dxaml/xcp)
foreach(part components components/offerableheap/lib plat/win/desktop plat/win/browserdesktop core/Parser common core control/common/shared/sl win/shared/sl win/UIUtils/winrt control/download dxaml/lib host pal/debug)
  add_subdirectory(${X}/${part} ${CMAKE_BINARY_DIR}/${part})
endforeach()

# Microsoft's line services are not open: the files that speak to them go, and nisse's line maker takes their place
get_property(_targets DIRECTORY ${X}/core PROPERTY BUILDSYSTEM_TARGETS)
function(_all_targets dir out)
  get_property(here DIRECTORY ${dir} PROPERTY BUILDSYSTEM_TARGETS)
  get_property(below DIRECTORY ${dir} PROPERTY SUBDIRECTORIES)
  foreach(d ${below})
    _all_targets(${d} more)
    list(APPEND here ${more})
  endforeach()
  set(${out} ${here} PARENT_SCOPE)
endfunction()
_all_targets(${X}/core _targets)
foreach(t ${_targets})
  get_target_property(s ${t} SOURCES)
  if(s AND "${s}" MATCHES "LsTextFormatter\\.cpp")
    list(FILTER s EXCLUDE REGEX "(/|^)(Ls[A-Za-z]*|[Ll]ine[Ss]ervices[Cc]allbacks|InlineObjectHandlers|TextStore|TextFormatter|TextRunCache|LineBreaking)\\.cpp$")
    list(APPEND s ${XAML}/compat/text/lines.cpp)
    set_property(TARGET ${t} PROPERTY SOURCES ${s})
    message(STATUS "line maker: nisse's, in ${t}")
  endif()
endforeach()

target_compile_definitions(OfferableHeap PRIVATE _WIN32_WINNT=_WIN32_WINNT_WIN10 WINVER=_WIN32_WINNT_WIN10 NTDDI_VERSION=NTDDI_WIN10_RS5)   # the others have them from a part that is not open

# the toolkit itself: every part in one library, under the name Windows gives it
set(W ${X}/dxaml/dllsrv/winrt)
set(_texts ${CMAKE_BINARY_DIR}/texts.o)
_add_custom_command(OUTPUT ${_texts} DEPENDS ${W}/windows.ui.Xaml.Common.rc
  COMMAND ${CMAKE_RC_COMPILER} -I ${X}/inc -I ${XAML}/compat -c 65001 ${W}/windows.ui.Xaml.Common.rc ${_texts})
add_library(nisse_xaml SHARED ${W}/dllentry.cpp ${XAML}/compat/rest.cpp ${XAML}/compat/content/device.cpp ${XAML}/compat/content/island.cpp ${XAML}/compat/content/input.cpp ${XAML}/compat/content/gestures.cpp ${XAML}/compat/content/colors.cpp ${XAML}/compat/content/controls.cpp ${XAML}/compat/makexbf.cpp ${_texts} ${W}/windows.ui.Xaml.def)
winui_configure_winrt_product_target(nisse_xaml EXCEPTION_POLICY COMPILER_ONLY)
target_precompile_headers(nisse_xaml PRIVATE ${W}/precomp.h)
target_include_directories(nisse_xaml PRIVATE ${W})
_all_targets(${CMAKE_CURRENT_SOURCE_DIR} _all)
set(_parts "")
foreach(t ${_all})
  get_target_property(kind ${t} TYPE)
  if(kind STREQUAL "STATIC_LIBRARY" AND NOT t MATCHES "^(ParserCoreStatic|ParserStaticPchLibrary|Phone.*)$")  # those are for other libraries
    list(APPEND _parts ${t})
  endif()
endforeach()
string(REPLACE ";" "," _parts "${_parts}")
target_link_libraries(nisse_xaml PRIVATE "$<LINK_GROUP:RESCAN,${_parts}>"
  runtimeobject windowscodecs shlwapi d3d11 dxgi d2d1 dwrite dxguid dwmapi xmllite coremessaging urlmon imm32 uxtheme dbghelp mfuuid ninput userenv powrprof advapi32 dcomp gdi32 ole32 oleaut32 uuid user32
  propsys pathcch rpcrt4 shell32 uiautomationcore crypt32 setupapi ntdll shcore winspool comdlg32)
target_link_options(nisse_xaml PRIVATE -static -Wl,--error-limit=0)
set_target_properties(nisse_xaml PROPERTIES PREFIX "" OUTPUT_NAME Windows.UI.Xaml)

# the controls that Microsoft moved out of the core, made by controls/make.py into ${XAML}/ctl: a library of its own beside the toolkit, with C++/WinRT and exceptions inside
file(STRINGS ${XAML}/ctl/units.txt _units)
list(TRANSFORM _units PREPEND ${XAML}/ctl/)
add_library(nisse_controls SHARED ${_units} ${XAML}/controls/controls.def)
target_compile_features(nisse_controls PRIVATE cxx_std_20)
target_compile_definitions(nisse_controls PRIVATE _WIN32_WINNT=0x0a00 NDEBUG)
target_compile_options(nisse_controls PRIVATE -fms-extensions -fms-compatibility-version=19.40 -fdeclspec -w -O1 "SHELL:-include crtdbg.h" "SHELL:-include cfloat" -ivfsoverlay ${XAML}/vfs2.yaml)
target_include_directories(nisse_controls PRIVATE ${XAML}/ctl ${XAML}/cw/inc ${XAML}/gen ${XAML}/compat ${XAML}/winc)
target_precompile_headers(nisse_controls PRIVATE ${XAML}/ctl/pch.h)
target_link_libraries(nisse_controls PRIVATE runtimeobject ole32 oleaut32 user32 uuid)
target_link_options(nisse_controls PRIVATE -static)
set_target_properties(nisse_controls PROPERTIES PREFIX "" OUTPUT_NAME Windows.UI.Xaml.Controls)
