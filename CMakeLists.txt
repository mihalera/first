# ==============================================================================
#
#   MiBoX - tape machine emulation (J37, Ampex 456, Studer A800,
#   Chrome, Type 111, GP9, Quantegy 499, RTM SM911)
#
#   This is the single source of truth for the build. The Projucer project
#   (first.jucer) and its generated Builds/ folder have been retired: every
#   setting that used to live there is reproduced below, but as text that the
#   build reads directly instead of as generated files that can drift.
#
#   Supported configurations
#     Windows : Visual Studio / x64                -> VST3, CLAP
#     macOS   : Xcode / universal (arm64 + x86_64) -> VST3, CLAP
#     Linux   : GCC / Clang x64                    -> VST3
#     Android : NDK (arm64-v8a)                    -> Standalone (the only format
#                                                    JUCE's CMake layer produces there)
#
#   The FORMATS list below is shared by the desktop platforms; JUCE selects what
#   each one can build.
#
# ==============================================================================

cmake_minimum_required(VERSION 3.22...4.0)

# ------------------------------------------------------------------------------
#  macOS deployment target.
#
#  THIS IS THE ONE SETTING THAT HAS TO BE HERE, ABOVE project(): CMake reads
#  CMAKE_OSX_DEPLOYMENT_TARGET once, while it initialises the toolchain, and a
#  value set further down this file is ignored without a word.
#
#  Why it cannot be left to the toolchain's own default. With the variable
#  unset, MACOSX_DEPLOYMENT_TARGET is left empty in the generated project, and
#  Xcode stamps every binary with its SDK's version - the version of the machine
#  that BUILT it. A build made on a macOS 15 runner therefore loads on macOS 15
#  and on nothing older: the host reports the plugin as unavailable, or, in
#  Logic and GarageBand, does not list it at all - on every machine a couple of
#  years behind the runner. Nothing in the build log says so; the failure lives
#  entirely in the user's copy of the plugin, which is the worst place for a
#  build setting to be wrong.
#
#  11.0 is the floor a UNIVERSAL build can have at all. The arm64 slice cannot
#  load on anything earlier (macOS 11 is the first arm64 release), and both
#  slices are one binary with one deployment target, so the x86_64 slice is
#  stamped with that same number rather than with one of its own. JUCE 9 itself
#  supports 10.11 and later, so nothing in this build asks for an API newer than
#  11.0 - the number is a promise about the users, not a requirement of the code.
#
#  Raise it (or set it to your own machine's version, which drops the
#  availability checks for older systems) with -DCMAKE_OSX_DEPLOYMENT_TARGET=...:
#  this default only fills in what nobody set.
# ------------------------------------------------------------------------------
set(J37_MACOS_DEPLOYMENT_TARGET "11.0" CACHE STRING
    "Minimum macOS version the plugin binaries are built to load on")

# CMAKE_HOST_SYSTEM_NAME rather than APPLE: `APPLE` is not defined until project()
# has run, and the variable has to be set before it. The host test also keeps this
# from applying a macOS floor to an Android cross build, where the minimum
# version is the platform's own business.
if(NOT CMAKE_OSX_DEPLOYMENT_TARGET
   AND CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin"
   AND (NOT CMAKE_SYSTEM_NAME OR CMAKE_SYSTEM_NAME STREQUAL "Darwin"))
    # Keep the effective default inspectable by the macOS CI bundle check.
    set(CMAKE_OSX_DEPLOYMENT_TARGET "${J37_MACOS_DEPLOYMENT_TARGET}" CACHE STRING
        "Minimum macOS version the plugin binaries are built to load on")
endif()

project(first
    VERSION 1.0.0
    DESCRIPTION "MiBoX"
    LANGUAGES C CXX)

# Keep the generated project files out of the source tree.
if(NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()

# Android: everything that ends up inside the Standalone wrapper's shared
# library - the JUCE modules, the Oboe runtime they bundle, and every CPM
# static library on the link line - must be position-independent. A shared
# object cannot reference a non-PIC static archive, and the link fails with
# "relocation R_AARCH64_... cannot be used against symbol ... recompile with
# -fPIC". Set before add_subdirectory(JUCE) so every target in the build
# inherits it. Desktop builds are untouched.
if(CMAKE_SYSTEM_NAME STREQUAL "Android")
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()

if(NOT DEFINED CMAKE_CXX_STANDARD)
    set(CMAKE_CXX_STANDARD 20)
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ------------------------------------------------------------------------------
#  The cmake/ modules this file includes. On the module path so include() names
#  files without a relative path, and so the set is one line to read.
#
#  Each subject that used to be a stretch of this one file lives in cmake/, as
#  its own file with its own comments:
#
#    cmake/J37Dependencies.cmake       every third-party fetch (CPM), and the
#                                      CPM configuration itself
#    cmake/J37VendorLibraries.cmake    Intel IPP / Apple vDSP discovery + wiring
#    cmake/J37BuildIdentity.cmake      the git hash printed by the editor
#    cmake/J37ThirdPartyWarnings.cmake warning suppression for vendored code
#    cmake/J37Tests.cmake              dev-only Catch2 / nanobench, opt-in
#    cmake/J37Platform.cmake           the Apple and Windows specifics
# ------------------------------------------------------------------------------
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# ------------------------------------------------------------------------------
#  JUCE
#
#  JUCE is a git submodule pinned at 9.0.5, checked out at JUCE/ next to this
#  file. Adding it as a subdirectory is all that is needed: there are no module
#  paths to configure and therefore none to get wrong per-platform, which was
#  the source of the absolute-path problems the Projucer setup had.
#
#  This comes BEFORE the dependency file, because chowdsp_utils and
#  foleys_gui_magic are JUCE modules and need JUCE on the CMake path.
# ------------------------------------------------------------------------------
option(J37_ENABLE_AAP "Build an Android Audio Plugin (AAP) module on Android" OFF)
set(J37_AAP_SOURCE_DIR "" CACHE PATH "AAP-JUCE source directory")
set(J37_AAP_CORE_SOURCE_DIR "" CACHE PATH "AAP core source directory (aap-core checkout)")
set(J37_AAP_JUCE_SOURCE_DIR "" CACHE PATH
    "Separate JUCE 9.0.5 checkout already prepared with AAP Android support")
set(J37_AAP_PATCHES_9_0_5 "" CACHE STRING
    "Semicolon-separated AAP patch files already applied to JUCE 9.0.5")

if(J37_ENABLE_AAP)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Android")
        message(FATAL_ERROR "J37_ENABLE_AAP is Android-only")
    endif()
    if(NOT J37_AAP_SOURCE_DIR OR NOT EXISTS "${J37_AAP_SOURCE_DIR}/cmake/AAPJuce.cmake")
        message(FATAL_ERROR "Set J37_AAP_SOURCE_DIR to an aap-juce checkout")
    endif()
    if(NOT J37_AAP_CORE_SOURCE_DIR OR NOT EXISTS "${J37_AAP_CORE_SOURCE_DIR}/include")
        message(FATAL_ERROR "Set J37_AAP_CORE_SOURCE_DIR to an aap-core checkout")
    endif()
    if(NOT J37_AAP_JUCE_SOURCE_DIR OR NOT EXISTS "${J37_AAP_JUCE_SOURCE_DIR}/CMakeLists.txt")
        message(FATAL_ERROR "Set J37_AAP_JUCE_SOURCE_DIR to a separately prepared JUCE 9.0.5 tree")
    endif()
    file(REAL_PATH "${J37_AAP_JUCE_SOURCE_DIR}" _j37_aap_juce_real)
    file(REAL_PATH "${CMAKE_CURRENT_SOURCE_DIR}/JUCE" _j37_pinned_juce_real)
    if(_j37_aap_juce_real STREQUAL _j37_pinned_juce_real)
        message(FATAL_ERROR "AAP support must not modify the pinned JUCE submodule")
    endif()
    if(NOT J37_AAP_PATCHES_9_0_5)
        message(FATAL_ERROR
            "aap-juce has no predefined patch set for JUCE 9.0.5. Supply a reviewed "
            "-DJ37_AAP_PATCHES_9_0_5=<patch1;patch2;...> set. The JUCE 9.0.0 patches "
            "are not assumed compatible with 9.0.5.")
    endif()
    set(JUCE_SOURCE_DIR "${J37_AAP_JUCE_SOURCE_DIR}")
    set(AAP_DIR "${J37_AAP_CORE_SOURCE_DIR}")
    include("${J37_AAP_SOURCE_DIR}/cmake/AAPJuce.cmake")
    aap_juce_configure(
        JUCE_SOURCE_DIR "${J37_AAP_JUCE_SOURCE_DIR}"
        AAP_DIR "${J37_AAP_CORE_SOURCE_DIR}"
        MODE PLUGIN
        JUCE_VERSION 9.0.5
        JUCE_PATCHES ${J37_AAP_PATCHES_9_0_5})
endif()

if(J37_ENABLE_AAP)
    add_subdirectory("${J37_AAP_JUCE_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")
else()
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
        message(FATAL_ERROR
            "JUCE submodule not found at ${CMAKE_CURRENT_SOURCE_DIR}/JUCE.\n"
            "Run: git submodule update --init --recursive")
    endif()
    add_subdirectory(JUCE)
endif()

# JUCE's Android Oboe target adds -Ofast for Release, which current Clang
# deprecates and repeats for every translation unit. Keep the same optimization
# semantics using Clang's supported spelling.
if(ANDROID AND CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND TARGET oboe)
    get_target_property(_j37_oboe_compile_options oboe COMPILE_OPTIONS)
    list(REMOVE_ITEM _j37_oboe_compile_options "$<$<CONFIG:RELEASE>:-Ofast>")
    list(APPEND _j37_oboe_compile_options
        "$<$<CONFIG:RELEASE>:-O3>"
        "$<$<CONFIG:RELEASE>:-ffast-math>")
    set_property(TARGET oboe PROPERTY COMPILE_OPTIONS "${_j37_oboe_compile_options}")
endif()

# ------------------------------------------------------------------------------
#  Third-party libraries (CPM). See cmake/J37Dependencies.cmake.
# ------------------------------------------------------------------------------
include(J37Dependencies)

# ------------------------------------------------------------------------------
#  Vendor vector libraries (Intel IPP / Apple vDSP). Discovery happens here;
#  wiring to the target happens after the target exists, via
#  j37_apply_vendor_libraries(first) below.
# ------------------------------------------------------------------------------
include(J37VendorLibraries)

# ------------------------------------------------------------------------------
#  Dev-only test libraries. Off by default; see cmake/J37Tests.cmake.
# ------------------------------------------------------------------------------
include(J37Tests)

# ------------------------------------------------------------------------------
#  Plugin target metadata
#
#  These values are the ones the Projucer project carried, preserved exactly so
#  that a plugin built with CMake is seen by hosts and by existing saved
#  sessions as the same plugin as before:
#
#    ManufacturerCode 0x4d616e75  ("Manu" - see the note below)
#    PluginCode       0x5a793539  ("Zy59")
#    Bundle ID        com.MCsmes.first
#    Product name     MiBoX
#
#  A rename changes PRODUCT_NAME, and with it the two names the plugin owns on
#  disk: the user-preset directory and the preset extension (ProcessorPresets.cpp).
#  The manufacturer code, the plugin code and the bundle ID are the plugin's
#  identity to hosts and to saved sessions and stay exactly as they are, so an
#  existing session still finds the plugin after a rename instead of ending up with
#  two entries side by side. The name has moved twice - Analog Saturator, Nonlin
#  Analog Saturator, now MiBoX - and the codes have not moved once.
# ------------------------------------------------------------------------------
# Set to TRUE to copy the built plugins into the user plugin folders as part of
# the build. Off by default so a CI build cannot silently write to the machine's
# plugin directories.
option(COPY_PLUGIN_AFTER_BUILD "Copy plugins to the user plugin folders after building" OFF)

# Renderer selection is compile-time because a plugin editor must create its
# graphics device and host-owned child surface on the UI thread. Native adapters
# create their device, command resources and presentation surface; unsupported
# platform/API combinations use the CPU fallback.
#
# SokolBackend.h selects the platform graphics API, and NativeRenderer_Sokol.cpp
# provides matching shader sources for desktop and GLES contexts.
set(J37_RENDER_BACKEND "SOKOL" CACHE STRING
    "Editor renderer: AUTO, OPENGL, VULKAN, METAL, D3D11, D3D12, SOKOL, BGFX, CPU")
set_property(CACHE J37_RENDER_BACKEND PROPERTY STRINGS
    AUTO OPENGL VULKAN METAL D3D11 D3D12 SOKOL BGFX CPU)
string(TOUPPER "${J37_RENDER_BACKEND}" J37_RENDER_BACKEND)
set(J37_RENDER_DEFINITIONS)
set(J37_NATIVE_RENDER_DEFINITIONS)
if(J37_RENDER_BACKEND STREQUAL "OPENGL")
    list(APPEND J37_RENDER_DEFINITIONS J37_RENDER_BACKEND_OPENGL=1)
elseif(J37_RENDER_BACKEND STREQUAL "VULKAN")
    list(APPEND J37_RENDER_DEFINITIONS J37_RENDER_BACKEND_VULKAN=1)
    find_package(Vulkan QUIET)
    # Complete scene backend: NativeRenderer_Vulkan.cpp draws the full
    # SceneFrame (SPIR-V from cmake/VulkanShaderGen.cmake, render pass with
    # depth, per-draw uniform blocks). J37_NATIVE_VULKAN means "the adapter
    # draws", and VulkanShaderGen drops it again when no validator is found,
    # so a machine without glslang keeps the CPU fallback instead of a
    # renderer that cannot compile its shaders.
    if(Vulkan_FOUND)
        list(APPEND J37_NATIVE_RENDER_DEFINITIONS J37_NATIVE_VULKAN=1)
    endif()
    # VK_USE_PLATFORM_WIN32_KHR=1 is added below as a compile definition,
    include(cmake/VulkanShaderGen.cmake)
elseif(J37_RENDER_BACKEND STREQUAL "METAL")
    list(APPEND J37_RENDER_DEFINITIONS J37_RENDER_BACKEND_METAL=1)
    if(APPLE)
        list(APPEND J37_NATIVE_RENDER_DEFINITIONS J37_NATIVE_METAL=1)
    endif()
elseif(J37_RENDER_BACKEND STREQUAL "D3D11")
    list(APPEND J37_RENDER_DEFINITIONS J37_RENDER_BACKEND_D3D11=1)
    # Complete scene backend on Windows: NativeRenderer_D3D11.cpp draws the
    # full SceneFrame (HLSL via D3DCompile, depth target, per-draw uniforms).
    # Off Windows the macro stays unset and the CPU fallback draws the deck.
    if(WIN32)
        list(APPEND J37_NATIVE_RENDER_DEFINITIONS J37_NATIVE_D3D11=1)
    endif()
elseif(J37_RENDER_BACKEND STREQUAL "D3D12")
    list(APPEND J37_RENDER_DEFINITIONS J37_RENDER_BACKEND_D3D12=1)
    # Complete scene backend on Windows; see D3D11 above.
    if(WIN32)
        list(APPEND J37_NATIVE_RENDER_DEFINITIONS J37_NATIVE_D3D12=1)
    endif()
elseif(J37_RENDER_BACKEND STREQUAL "SOKOL")
    # Use the platform-matched shader dialect (desktop GLSL or GLSL ES).
    list(APPEND J37_RENDER_DEFINITIONS J37_RENDER_BACKEND_SOKOL=1)
    list(APPEND J37_NATIVE_RENDER_DEFINITIONS J37_NATIVE_SOKOL=1)
elseif(J37_RENDER_BACKEND STREQUAL "BGFX")
    list(APPEND J37_RENDER_DEFINITIONS J37_RENDER_BACKEND_BGFX=1)
    # Complete scene backend when shaderc is available. cmake/BgfxShaderGen.cmake
    # compiles the tape-scene .sc shaders into the generated
    # TapeSceneBgfxCompiled.h, but it needs the shadercExecutable target that
    # j37_setup_graphics_backend() creates when it fetches bgfx.cmake - so it
    # runs after that call near the target link below, not here. J37_NATIVE_BGFX=1
    # means "the adapter draws"; it is appended below only when shaderc ran,
    # exactly like the Vulkan branch above, so a machine without the tool stays
    # PENDING/CPU.
    set(J37_BGFX_NATIVE_CANDIDATE TRUE)
elseif(J37_RENDER_BACKEND STREQUAL "CPU")
    list(APPEND J37_RENDER_DEFINITIONS J37_RENDER_BACKEND_CPU=1)
elseif(NOT J37_RENDER_BACKEND STREQUAL "AUTO")
    message(FATAL_ERROR "Unknown J37_RENDER_BACKEND='${J37_RENDER_BACKEND}'")
endif()

# Keep platform mistakes visible at configure time. These checks do not claim
# that the native backend is implemented; they only prevent a Metal build on
# Windows or a D3D build on macOS from looking like a supported configuration.
if(J37_RENDER_BACKEND STREQUAL "METAL" AND NOT APPLE)
    message(WARNING "J37_RENDER_BACKEND=METAL requested on a non-Apple platform; CPU fallback will be used")
elseif((J37_RENDER_BACKEND STREQUAL "D3D11" OR J37_RENDER_BACKEND STREQUAL "D3D12") AND NOT WIN32)
    message(WARNING "${J37_RENDER_BACKEND} requested on a non-Windows platform; CPU fallback will be used")
elseif(J37_RENDER_BACKEND STREQUAL "VULKAN")
    find_package(Vulkan QUIET)
    if(NOT Vulkan_FOUND)
        message(WARNING "J37_RENDER_BACKEND=VULKAN selected but the Vulkan SDK/loader was not found; CPU fallback will be used")
    endif()
endif()

# The bundle id lives in a variable rather than inline in the juce_add_plugin call
# so that anything else that has to agree with it reads the one copy. Written twice,
# the two copies drift and Xcode starts warning that the Info.plist and the
# PRODUCT_BUNDLE_IDENTIFIER build setting disagree.
set(J37_BUNDLE_ID "com.MCsmes.first")

# The CLAP identity, in a variable for the same reason and for one more: it is
# written into the wrapper's Info.plist by clap-juce-extensions and into an Xcode
# build setting by the CLAP block below, and those two are exactly what Xcode
# compares when it reports "User-supplied CFBundleIdentifier value
# 'com.mcsmes.mibox' ... must be the same as the PRODUCT_BUNDLE_IDENTIFIER build
# setting value ''". It is deliberately NOT J37_BUNDLE_ID: a CLAP host keys the
# session state it saves on CLAP_ID, and com.mcsmes.mibox is the id this product
# has carried since the wrapper was added, so it must not change either.
set(J37_CLAP_ID "com.mcsmes.mibox")

# The format list is platform-conditional because JUCE exposes different plugin
# kinds on Android. An unsupported FORMATS entry is intersected away; leaving
# Android with no active format would produce no wrapper to link.
# Standalone is included on desktop so the plugin can run without a host - it is
# a self-contained app over the same SharedCode, not an extra format.
#
# AU and AUv3 are deliberately absent: they are Apple-only formats, and adding
# one back is a single word here - JUCE builds the wrapper on macOS, and the CI
# job that verifies it has to be extended in the same change.
set(J37_PLUGIN_FORMATS VST3 Standalone)
if(CMAKE_SYSTEM_NAME STREQUAL "Android")
    set(J37_PLUGIN_FORMATS Standalone)
endif()

juce_add_plugin(first
    COMPANY_NAME                "MCsmes"
    COMPANY_WEBSITE             "https://www.MCsmes.com"
    COMPANY_EMAIL               ""
    BUNDLE_ID                   "${J37_BUNDLE_ID}"

    # These two codes are the plugin's identity to every host. They are
    # deliberately NOT "corrected" to match the company name:
    #
    #   ManufacturerCode 0x4d616e75  "Manu"
    #   PluginCode       0x5a793539  "Zy59"
    #
    # 0x4d616e75 is the ASCII for "Manu" - the default that JUCE's template
    # supplies, and the value the Projucer project has always carried. The plugin
    # code was customised but the manufacturer code never was.
    #
    # Hosts key their plugin registry and their saved sessions on this PAIR, so
    # changing either one makes the plugin look like a different product:
    # existing sessions would not find it, and users would end up with both old
    # and new entries installed side by side. "Manu" therefore stays exactly as
    # it is, however odd it looks next to the company name.
    PLUGIN_MANUFACTURER_CODE    Manu
    PLUGIN_CODE                 Zy59
    PRODUCT_NAME                "MiBoX"
    DESCRIPTION                 "Nonlinear analog tape saturation and magnetic coloration"
    FORMATS                     ${J37_PLUGIN_FORMATS}

    #  THE APPLICATION ICON, which is the file's own icon and the one the window
    #  shows in its title bar.
    #
    #  Without these two the build has no icon at all: juceaide generates no
    #  icon.ico and no .icns, so Windows draws the generic white-page-with-a-
    #  window default on the Standalone's .exe (and on its taskbar button and
    #  Alt-Tab entry), and the macOS .app carries the stock application icon.
    #  That is exactly what "there is no icon in the Standalone" was: nothing
    #  was broken, the artwork was simply never handed to the toolkit.
    #
    #  These are the plugin target's properties, not the wrapper's, and that is
    #  deliberate: JUCE's _juce_configure_bundle() reads JUCE_ICON_BIG from the
    #  SOURCE target when it configures every wrapper's bundle, so one pair here
    #  covers the VST3/CLAP bundles and the Standalone app alike. Writing it per
    #  wrapper would be more places to forget.
    #
    #  ICON_BIG is the brand mark - the reel face, 256 x 256, which is the
    #  largest square the asset pack carries and the size Windows and macOS want
    #  for the big slots. ICON_SMALL is the window icon the panel already draws
    #  in its own title bar (64 x 64), so the small sizes in the generated .ico
    #  are the same picture the panel uses rather than a downscaled copy of the
    #  other one. Both are PNGs from Assets/: juceaide does the conversion, so
    #  there is no second, hand-maintained .ico or .icns to drift from them.
    ICON_BIG                    "${CMAKE_CURRENT_SOURCE_DIR}/Assets/brand_mark.png"
    ICON_SMALL                  "${CMAKE_CURRENT_SOURCE_DIR}/Assets/window_icon.png"

    # An EFFECT first: the identity, the bus layout and every saved session are
    # the effect's, and IS_SYNTH stays FALSE so a host keeps handing it audio
    # input. The second category is the "also" the user asked for rather than a
    # replacement: Fx|Instrument is Steinberg's own value for an effect a host may
    # load as an instrument too (Vst::PlugType::kInstrument), so hosts that list
    # VSTi entries offer MiBoX there as well as under FX. The second category is
    # additive: FX stays the main one and no FX entry goes away. NEEDS_MIDI_INPUT
    # is what an instrument instance needs to be offered at all.
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     ${COPY_PLUGIN_AFTER_BUILD}
    VST3_CATEGORIES             Fx Instrument)

# Stage 0 / §13b modular core seam: expose the shared static library under its
# product-neutral target alias `mibox_core` while keeping host plugin IDs
# (`Manu`/`Zy59`/`com.mcsmes.mibox`) and existing `first` test targets intact.
if(NOT TARGET mibox_core)
    add_library(mibox_core ALIAS first)
endif()

if(J37_ENABLE_AAP)
    # Called after JUCE and this plugin target exist. Adds the AAP JUCE module,
    # target-specific defines/include paths, and Android runtime dependencies.
    aap_juce_plugin(TARGET first AAP_DIR "${J37_AAP_CORE_SOURCE_DIR}")
endif()

# ------------------------------------------------------------------------------
#  The Android library's name is part of the APK's contract.
#
#  On Android the Standalone wrapper is not an executable: it is a shared
#  library that JUCE's Java classes load with a fixed name,
#  `System.loadLibrary ("juce_jni")` (juce_core/native/javacore/init/.../Java.java).
#  CMake's JUCE layer deliberately leaves the file named after the target on
#  Android (`_juce_set_output_name` is a no-op there), so a Gradle project would
#  have to rename the artefact before packaging it - a step that is easy to miss
#  and invisible when wrong, because the APK still builds and then dies on
#  launch with UnsatisfiedLinkError. Setting the output name here makes the
#  build produce the one name the loader asks for.
#
#  Desktop builds are untouched: a Standalone wrapper there is an executable and
#  keeps its product name.
# ------------------------------------------------------------------------------
if(CMAKE_SYSTEM_NAME STREQUAL "Android" AND TARGET first_Standalone)
    set_target_properties(first_Standalone PROPERTIES
        OUTPUT_NAME "juce_jni"

        #  The Android launcher does not link against the app: JuceApp loads
        #  this library, then juce_juceEventsAndroidStartApp() resolves
        #  `juce_CreateApplication` with dlsym (juce_Messaging_android.cpp).
        #  JUCE builds every plugin wrapper with -fvisibility=hidden, which is
        #  right for a plugin whose entry points are called through its host,
        #  but a hidden symbol is absent from the dynamic symbol table and
        #  dlsym cannot see it - the APK would install, launch, and find no
        #  application object. The Android artefact is an application, so its
        #  entry point is exported. Desktop wrappers keep the hidden default.
        C_VISIBILITY_PRESET default
        CXX_VISIBILITY_PRESET default
        VISIBILITY_INLINES_HIDDEN FALSE)

    #  Both names are entry points to the Android loader, not to code the
    #  linker can see calling them: the factory is defined but never called
    #  inside the image, and JNI_OnLoad sits in a libfirst.a member that no
    #  other object needs. `--gc-sections` would therefore be free to drop
    #  either - and the APK would install and then fail at System.loadLibrary
    #  or at the first Java call. Naming them undefined keeps them, and turns a
    #  future JUCE rename into a link error rather than a launch-time one.
    target_link_options(first_Standalone PRIVATE
        "-Wl,--undefined=juce_CreateApplication"
        "-Wl,--undefined=JNI_OnLoad"
        # The third entry point, and the one that was missing: Diag.setLogPath is
        # called by Diag.java through JNI and by NOTHING inside the image, so the
        # archive member holding Source/Diagnostics/AndroidBridge.cpp was never
        # pulled in and the symbol was absent from libjuce_jni.so. The APK
        # installed and launched, and the trace stopped at exactly that call with
        # UnsatisfiedLinkError - which is the report that showed the flag is
        # needed, not optional.
        "-Wl,--undefined=Java_com_mcsmes_mibox_Diag_setLogPath")
endif()

# ------------------------------------------------------------------------------
#  Third-party warning suppression. See cmake/J37ThirdPartyWarnings.cmake.
# ------------------------------------------------------------------------------
include(J37ThirdPartyWarnings)
j37_apply_thirdparty_warnings(first)

# ------------------------------------------------------------------------------
#  CLAP - the one format JUCE does not produce.
#
#  CLAP is deliberately NOT in FORMATS above, and cannot be: JUCE's plugin-kind
#  list has no CLAP in it, so juce_add_plugin would intersect the name away and
#  this build would ship one wrapper fewer with nothing in the log to say so.
#  clap-juce-extensions wraps the JUCE target instead - it compiles CLAP's own
#  entry point into a MODULE target called first_CLAP, linking the SAME shared
#  code the VST3 wrapper links, so the CLAP build is not a second copy of
#  the processor and cannot drift from the others.
#
#  What that means for the build:
#
#    * `cmake --build build` builds it too, because the target is part of ALL.
    #      There is no separate switch to forget.
    #    * its artefact is first_CLAP, a file on Linux and Windows and a .clap
    #      bundle on macOS - the platform's own convention, which is what a host
    #      expects to find in its CLAP folder.
    #    * Android is excluded. It is Standalone-only and cannot load a CLAP
    #      module.
#
#  CLAP_ID is the plugin's reverse-DNS identity to a CLAP host and is the key a
#  host saves session state under, so it is as load-bearing as PLUGIN_CODE is to
#  a VST3 host: it must never change once shipped. It is the product's name
#  rather than the CMake target's, because "first" is the target name and MiBoX
#  is the product a host lists.
#
#  The features are CLAP's own vocabulary - audio-effect, distortion, stereo -
#  and they are what a host filters and sorts by. `instrument` is notably NOT
#  among them: CLAP has no "effect that is also an instrument" middle ground, and
#  a host that offered this one as a synth would be offering a channel with no
#  note input. The dual listing above is VST3's, where Steinberg defines it.
# ------------------------------------------------------------------------------
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Android")
    clap_juce_extensions_plugin(TARGET first
        CLAP_ID         "${J37_CLAP_ID}"
        CLAP_FEATURES   audio-effect distortion stereo)

    # The plist and the build setting have to agree; see J37_CLAP_ID above. Only
    # the Xcode generator has the setting at all, and the wrapper target exists on
    # every desktop platform, hence both halves of the guard.
    if(APPLE AND TARGET first_CLAP)
        set_target_properties(first_CLAP PROPERTIES
            XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${J37_CLAP_ID}")
    endif()
endif()

# ------------------------------------------------------------------------------
#  No generated JuceHeader.h
#
#  Every source and test file names the exact JUCE module headers it uses,
#  and BinaryData.h comes directly from juce_add_binary_data(PluginResources).
#  Omitting juce_generate_juce_header(first) avoids building and exposing an
#  unused monolithic header.
# ------------------------------------------------------------------------------

# ------------------------------------------------------------------------------
#  Sources
#
#  Source/PluginProcessor.cpp and PluginEditor.cpp are the plugin's two halves,
#  and each has been split by CONCERN rather than by size: the processor's
#  parameter table and its preset/state code are files of their own beside it, and
#  the editor has been split into the files under Source/GUI/ that draw for it - the
#  look-and-feels, the meters, the interface-sound engine, and then its own build,
#  its theme, its paint and its tick, which is why EditorSetup/Theme/Paint/Timer.cpp
#  are here rather than left out: PluginEditor.cpp DEFINES none of those four any
#  more, so a list that still names only PluginEditor.cpp links nothing that a
#  window needs. JUCE supplies the plugin entry points itself, so there is no main()
#  in any target.
#
#  The headers a split produces are not listed: a header is reached through the
#  include path (target_include_directories below), and tests/editor/
#  check_editor_juce.sh compiles every one of them on its own, which is what would
#  catch a header that is only ever reached accidentally.
# ------------------------------------------------------------------------------
target_sources(first PRIVATE
    Source/PluginProcessor.cpp
    Source/ParameterTable.cpp
    Source/ProcessorPresets.cpp
    Source/ProcessorSignalPath.cpp
    Source/DSP/NoiseDecoder.cpp
    Source/Diagnostics/DiagCore.cpp
    Source/Diagnostics/ShutdownWatchdog.cpp
    Source/Diagnostics/Platform.cpp
    Source/PluginEditor.cpp
    Source/GUI/EditorSetup.cpp
    Source/GUI/EditorTheme.cpp
    Source/GUI/EditorPaint.cpp
    Source/GUI/EditorTimer.cpp
    Source/GUI/EditorV4Shell.cpp
    Source/GUI/MixBoxLookAndFeel.cpp
    Source/GUI/EditorMeters.cpp
    Source/GUI/UiSoundEngine.cpp
    Source/GUI/TapeScene.cpp
    Source/GUI/TapeSceneFrame.cpp
    Source/GUI/SceneFrame.cpp
    Source/GUI/NativeRenderer.cpp
    Source/GUI/NativeRenderer_D3D11.cpp
    Source/GUI/NativeRenderer_D3D12.cpp
    Source/GUI/NativeRenderer_Vulkan.cpp
    Source/GUI/NativeRenderer_Sokol.cpp
    Source/GUI/SokolGfxImpl.cpp
    Source/GUI/NativeRenderer_Bgfx.cpp
    Source/GUI/RenderBackend.h)

target_include_directories(first PRIVATE Source)

if(APPLE)
    target_sources(first PRIVATE Source/GUI/NativeRenderer_Metal.mm)
endif()

if(ANDROID)
    # The one exported JNI method the launcher half of the diagnostic trace calls.
    target_sources(first PRIVATE Source/Diagnostics/AndroidBridge.cpp)
endif()

if(WIN32)
    # The shutdown report walks the stacks of the message, GL and audio threads,
    # which is DbgHelp's StackWalk64 and its symbol handler.
    target_link_libraries(first PRIVATE dbghelp)
endif()
# ------------------------------------------------------------------------------
#  HIIR: the alternative oversampling chain.
#
#  Header-only, WTFPL, vendored under ThirdParty/hiir as a submodule like every
#  other library there. It is linked whenever the checkout has it, because
#  Source/DSP/Oversampler.h includes it: the link line is the include path, and a
#  target that is linked only in one configuration would make
#  tests/linkline/check_linkline.py's two questions disagree with each other.
#
#  J37_OVERSAMPLER decides which chain the BUILD uses. HIIR is the default
#  since the flip: it is 45 to
#  65 % cheaper on the filters and the null test there accepts the (phase-only)
#  difference from the JUCE chain. JUCE stays a valid value, and the seam falls
#  back to it on a tree without the HIIR submodule - see Oversampler.h.
#  The JUCE chain is selected here for a whole-build A/B:
#
#      cmake -B build-juce -DJ37_OVERSAMPLER=JUCE -DJ37_BUILD_TESTS=ON
#      cmake --build build-juce --target j37_process_block_profile
#
#  tests/processor_profile.cpp also times both chains inside ONE binary, so the
#  per-filter comparison does not need a second build tree at all.
#
#  tests/processor_profile.cpp and tests/oversampler_null.cpp measure what the
#  two chains cost and how they differ; docs/oversampler-null-test.md records the
#  null result. Change the value below only with a fresh measurement that says so.
# ------------------------------------------------------------------------------
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/hiir/Upsampler2xSse.h")
    #  The include root is ThirdParty, not ThirdParty/hiir: every HIIR header
    #  includes its siblings as "hiir/def.h", so the folder has to be found BY
    #  THAT NAME. This is the same arrangement signalsmith-linear gets, and it is
    #  also what makes the probe's __has_include(<hiir/Upsampler2xSse.h>) true.
    j37_declare_header_only_library(hiir "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty")
    target_link_libraries(first PRIVATE hiir)
endif()

#  A STRING, not an option(): option() reads its third argument as a boolean, so
#  "JUCE" would have become OFF and the HIIR branch would have looked selected
#  while the switch said default. The guard below also repairs a cache entry left
#  as a BOOL by that first version, which would otherwise keep winning.
set(J37_OVERSAMPLER "HIIR" CACHE STRING
    "Oversampling filter chain: HIIR (SIMD polyphase IIR, default) or JUCE (polyphase IIR)")
set_property(CACHE J37_OVERSAMPLER PROPERTY STRINGS JUCE HIIR)

if(NOT J37_OVERSAMPLER STREQUAL "JUCE" AND NOT J37_OVERSAMPLER STREQUAL "HIIR")
    set(J37_OVERSAMPLER "HIIR" CACHE STRING
        "Oversampling filter chain: HIIR (SIMD polyphase IIR, default) or JUCE (polyphase IIR)" FORCE)
endif()

if(J37_OVERSAMPLER STREQUAL "HIIR")
    target_compile_definitions(first PRIVATE J37_OVERSAMPLING_HIIR=1)
    message(STATUS "Oversampling filter chain: HIIR (SIMD polyphase IIR)")
else()
    message(STATUS "Oversampling filter chain: JUCE (polyphase IIR)")
endif()

if(TARGET Vulkan::Vulkan)
    target_link_libraries(first PRIVATE Vulkan::Vulkan)
endif()
if(J37_RENDER_BACKEND STREQUAL "VULKAN" AND TARGET J37_VULKAN_SHADERS)
    target_include_directories(first PRIVATE "${CMAKE_BINARY_DIR}/generated/vulkan")
    add_dependencies(first J37_VULKAN_SHADERS)
endif()
if(J37_RENDER_BACKEND STREQUAL "BGFX" AND TARGET J37_BGFX_SHADERS)
    target_include_directories(first PRIVATE "${CMAKE_BINARY_DIR}/generated/bgfx")
    add_dependencies(first J37_BGFX_SHADERS)
endif()
if(WIN32 AND (J37_RENDER_BACKEND STREQUAL "D3D11" OR J37_RENDER_BACKEND STREQUAL "D3D12"))
    target_link_libraries(first PRIVATE d3d11 d3dcompiler dxgi dxguid)
endif()
if(WIN32 AND J37_RENDER_BACKEND STREQUAL "D3D12")
    target_link_libraries(first PRIVATE d3d12)
elseif(APPLE AND J37_RENDER_BACKEND STREQUAL "METAL")
    # JUCE 9 exposes no separate juce::MetalContext CMake target; its native
    # Metal support is provided by JUCE's GUI modules plus these frameworks.
    target_link_libraries(first PRIVATE "-framework Metal" "-framework QuartzCore")
endif()

# WGPU and DAWN stay inside j37_setup_graphics_backend without being accepted by
# J37_RENDER_BACKEND, because neither has an adapter here yet. What this target
# compiles is OpenGL, Metal, SOKOL, D3D11, D3D12 and VULKAN as complete scene
# backends; BGFX is a selectable PENDING value whose adapter presents only a
# cleared surface. SOKOL is the desktop default and OPENGL the Android default;
# RenderBackend.h routes the staged native values to the CPU fallback until their
# drawScene path is complete.

# ------------------------------------------------------------------------------
#  Embedded resources - the factory presets and the translation tables.
#
#  Both used to live in the C++ source: the twenty-six factory presets were a
#  160-field struct plus twenty-six rows of hand-written initialisers (about 290
#  lines of numbers), and every string was a literal. Neither belongs there. A
#  preset is DATA, and data that lives in code can only be changed by a
#  programmer, reviewed as a diff of numbers, and rebuilt to take effect.
#
#  So each preset is a JSON file of its own under Source/Presets/Factory, and
#  each language is a JUCE .txt mapping table under Source/Translations. Both
#  are compiled into the binary, so the factory presets cannot be deleted by the
#  user and the translations need no files beside the plugin.
#
#  The ORDER of the presets is a list, and the list is the only place it is
#  written: FactoryPresetIndex.h is generated from this same variable, so the
#  C++ cannot disagree with the build about which file is preset 3. Adding a
#  preset is one line here and one new file - the loader, the count and the
#  preset box all derive themselves.
# ------------------------------------------------------------------------------
set(FACTORY_PRESET_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Source/Presets/Factory")

set(FACTORY_PRESET_FILES
    ${FACTORY_PRESET_DIR}/default.json
    ${FACTORY_PRESET_DIR}/minimum.json
    ${FACTORY_PRESET_DIR}/maximum.json
    ${FACTORY_PRESET_DIR}/gentle_warmth.json
    ${FACTORY_PRESET_DIR}/bus_glue_tape.json
    ${FACTORY_PRESET_DIR}/drum_slam.json
    ${FACTORY_PRESET_DIR}/vintage_lo_fi.json
    ${FACTORY_PRESET_DIR}/wide_master.json
    ${FACTORY_PRESET_DIR}/clean_glue.json
    ${FACTORY_PRESET_DIR}/saturated_crunch.json
    ${FACTORY_PRESET_DIR}/wobbly_cassette.json
    ${FACTORY_PRESET_DIR}/bright_air_tape.json
    ${FACTORY_PRESET_DIR}/mix_saturation.json
    ${FACTORY_PRESET_DIR}/master_bounce.json
    ${FACTORY_PRESET_DIR}/vocal_rail.json
    ${FACTORY_PRESET_DIR}/drum_room_warm.json
    ${FACTORY_PRESET_DIR}/bass_weight.json
    ${FACTORY_PRESET_DIR}/master_safety.json
    ${FACTORY_PRESET_DIR}/lo_fi_radio.json
    ${FACTORY_PRESET_DIR}/ferric_master.json
    ${FACTORY_PRESET_DIR}/british_valve.json
    ${FACTORY_PRESET_DIR}/plexi_bite.json
    ${FACTORY_PRESET_DIR}/iron_bloom.json
    ${FACTORY_PRESET_DIR}/twelve_bit_bounce.json
    ${FACTORY_PRESET_DIR}/dubplate_dub.json
    ${FACTORY_PRESET_DIR}/shellac_radio.json
    ${FACTORY_PRESET_DIR}/transient_punch.json
    ${FACTORY_PRESET_DIR}/soft_touch.json
    ${FACTORY_PRESET_DIR}/tight_bus.json
    ${FACTORY_PRESET_DIR}/fuzz_stack.json
    ${FACTORY_PRESET_DIR}/broken_bits.json
    ${FACTORY_PRESET_DIR}/wide_chorus.json
    ${FACTORY_PRESET_DIR}/dub_echo.json
    ${FACTORY_PRESET_DIR}/vocal_presence.json
    ${FACTORY_PRESET_DIR}/bass_console.json
    ${FACTORY_PRESET_DIR}/template_empty.json
    ${FACTORY_PRESET_DIR}/template_mixing.json
    ${FACTORY_PRESET_DIR}/template_mastering.json
    ${FACTORY_PRESET_DIR}/vocal_modern_pop.json
    ${FACTORY_PRESET_DIR}/vocal_intimate_warm.json
    ${FACTORY_PRESET_DIR}/vocal_radio_broadcast.json
    ${FACTORY_PRESET_DIR}/vocal_rap_punch.json
    ${FACTORY_PRESET_DIR}/vocal_thick_doubler.json
    ${FACTORY_PRESET_DIR}/vocal_hard_tune.json
    ${FACTORY_PRESET_DIR}/master_streaming_loud.json
    ${FACTORY_PRESET_DIR}/master_club_impact.json
    ${FACTORY_PRESET_DIR}/master_analog_silk.json
    ${FACTORY_PRESET_DIR}/master_auto_balance.json
    ${FACTORY_PRESET_DIR}/drums_tight_kit.json
    ${FACTORY_PRESET_DIR}/drums_808_sub_punch.json
    ${FACTORY_PRESET_DIR}/drums_overhead_silk.json
    ${FACTORY_PRESET_DIR}/drums_parallel_crush.json
    ${FACTORY_PRESET_DIR}/bass_sub_foundation.json
    ${FACTORY_PRESET_DIR}/bass_di_growl.json
    ${FACTORY_PRESET_DIR}/bass_clean_pocket.json
    ${FACTORY_PRESET_DIR}/bus_mix_unmask.json
    ${FACTORY_PRESET_DIR}/bus_console_mojo.json
    ${FACTORY_PRESET_DIR}/guitar_clean_shimmer.json
    ${FACTORY_PRESET_DIR}/sat_glass_harmonics.json
    ${FACTORY_PRESET_DIR}/space_vocal_plate.json
    ${FACTORY_PRESET_DIR}/space_ethereal_hall.json
    ${FACTORY_PRESET_DIR}/cleanup_dialog_rescue.json
    ${FACTORY_PRESET_DIR}/cleanup_hum_noise_fix.json
    ${FACTORY_PRESET_DIR}/creative_spectral_drift.json
    ${FACTORY_PRESET_DIR}/template_vocal.json)

# A guard, not a convention: a path that does not exist is a typo, and CMake
# would otherwise pass it to the binary-data builder and fail with a message
# about a generated C++ symbol rather than about the file you meant to name.
foreach(preset_file IN LISTS FACTORY_PRESET_FILES)
    if(NOT EXISTS "${preset_file}")
        message(FATAL_ERROR "Factory preset not found: ${preset_file}")
    endif()
endforeach()

set(TRANSLATION_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Source/Translations")
set(TRANSLATION_FILES
    ${TRANSLATION_DIR}/en.txt
    ${TRANSLATION_DIR}/uk.txt)

foreach(translation_file IN LISTS TRANSLATION_FILES)
    if(NOT EXISTS "${translation_file}")
        message(FATAL_ERROR "Translation table not found: ${translation_file}")
    endif()
endforeach()

# ==============================================================================
#  Optional panel art.
#
#  The panel is drawn from code - palettes, arithmetic, no bitmaps - and the files
#  below are the additive layer: theme materials, saturation, UI, model and meter
#  glyphs, preset tiles, brand marks and help illustrations, named by
#  Source/GUI/PanelAssetSlots.h and loaded through Source/GUI/PanelAssets.h.
#  Nothing here is required: when the glob is empty the
#  plugin builds and behaves exactly as before, and every draw site falls back to
#  its own drawn panel. Drop a file in Assets/ and reconfigure; that is the whole
#  install step, because the bytes are embedded in the plugin rather than shipped
#  beside it.
# ==============================================================================
set(PANEL_ASSET_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Assets")
file(GLOB PANEL_ASSET_FILES CONFIGURE_DEPENDS
    "${PANEL_ASSET_DIR}/*.png"
    "${PANEL_ASSET_DIR}/*.jpg"
    "${PANEL_ASSET_DIR}/*.jpeg")
list(SORT PANEL_ASSET_FILES)

set(SCENE_MODEL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Assets/models")
file(GLOB SCENE_MODEL_FILES CONFIGURE_DEPENDS
    "${SCENE_MODEL_DIR}/*.j37mesh")
list(SORT SCENE_MODEL_FILES)

juce_add_binary_data(PluginResources
    HEADER_NAME BinaryData.h
    NAMESPACE BinaryData
    SOURCES ${FACTORY_PRESET_FILES} ${TRANSLATION_FILES} ${PANEL_ASSET_FILES} ${SCENE_MODEL_FILES})

# The index header: the preset list, in order, as data. Written from the same
# CMake variable that feeds juce_add_binary_data, so the two cannot drift.
# juceaide names a resource's symbol after its file name with '.' and ' ' turned
# into '_'; every preset file is named with [a-z0-9_] precisely so that rule is
# the identity here, and the two lines that derive one from the other can be
# read at a glance instead of having to be trusted.
set(FACTORY_PRESET_INDEX "")
foreach(preset_file IN LISTS FACTORY_PRESET_FILES)
    get_filename_component(preset_name "${preset_file}" NAME)
    string(REGEX REPLACE "\\.json$" "" preset_symbol "${preset_name}")
    string(APPEND FACTORY_PRESET_INDEX
           "    { BinaryData::${preset_symbol}_json, BinaryData::${preset_symbol}_jsonSize },\n")
endforeach()

file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/generated/FactoryPresetIndex.h"
"// ==============================================================================
//  GENERATED - do not edit.
//
//  Written by CMakeLists.txt from FACTORY_PRESET_FILES, the same list that
//  feeds juce_add_binary_data. The order here is the order of the preset box,
//  the undo label and the badge, all of which index by POSITION - so this file
//  existing at all is the point: there is no second list of preset names in the
//  source left to fall out of step with the files.
//
//  Add a preset: drop the JSON in Source/Presets/Factory and add one line to
//  FACTORY_PRESET_FILES. Nothing else changes.
// ==============================================================================
#pragma once

namespace FactoryPresetIndex
{
    struct Entry { const char* data; int size; };

    // const, NOT constexpr: juce_add_binary_data declares each resource as
    // `extern const char name[]`, and an extern array of unknown size is not a
    // constant expression - so `constexpr` here is a hard compile error, in
    // every translation unit that includes this header, on every platform. The
    // table is still initialised once and lives in the header; it just is not
    // a compile-time constant, which nothing here needs it to be.
    inline const Entry entries[] {
${FACTORY_PRESET_INDEX}    };
}
")

# target_sources on a binary-data target is what adds its generated directory to
# this target's include path and makes the build depend on it being regenerated.
# The generated index is written above, not by juce_add_binary_data, so it needs
# its own include directory. FactoryPresetIndex.h is the only header the plugin
# includes from here.
target_include_directories(first PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")

# ------------------------------------------------------------------------------
#  Module set
#
#  Only the modules the plugin actually uses. The Projucer project enabled
#  twenty-four, of which most were unused; this list is what the source needs:
#
#    audio_processors  AudioProcessor, the parameter tree, format wrappers
#    audio_utils       shared plugin UI helpers
#    dsp               Oversampling, AudioBlock (used by processTapeEngine)
#    gui_extra         drawing extras used by the editor
#    opengl            OpenGLContext, a best-effort accelerator for the panel
#
#  audio_devices and cryptography are not used by this plugin directly. They are
#  listed because foleys_gui_magic DECLARES them as module dependencies in its
#  own header, and juce_add_modules resolves a module's dependencies from the
#  linking target's module list - leaving them out fails the configure with a
#  missing module error rather than at link time.
# ------------------------------------------------------------------------------
# ------------------------------------------------------------------------------
#  What the binary is actually made of.
#
#  Every entry below is a library some line of Source/ includes, and nothing else
#  is here. That rule is new, and it is checked: tests/linkline/check_linkline.py
#  reads this call and the include lines out of Source/ and fails when a linked
#  target has no caller. Until it was applied the line carried eighteen targets
#  that no file of the plugin's own code named - a second FFT (four of them, in
#  fact, against the one pocketfft the spectrum analyser uses), a second decoder
#  stack, a second GUI toolkit, a socket library, two rival pitch detectors and
#  a reverb - each of them fetched, configured, compiled into an archive and
#  handed to the linker so it could be discarded, on five platforms per run.
#
#  The PACKAGES are still declared in cmake/J37Dependencies.cmake: the fetch is
#  what makes "use it" a one-line change, and several of the removed entries are
#  candidates for a stage that does not exist yet (dr_libs for a file the IR
#  stage might read, the pitch trackers for a second opinion on PitchTracker).
#  Two of them have since come back, and they are the model for how: dattorro_verb
#  is linked below because Source/DSP/DattorroRoom.h calls it and tests/reverb
#  renders through it, and signalsmith-stretch because the corrector calls its
#  header - header-only, so what the link line carries is the include path - in
#  that order both times: the caller first, the harness with it.
#  What is not true is that the shipping plugin links them, and the link line is
#  a claim about the binary rather than about intent.
#
#  `signalsmith-stretch` left with the rest of them, and it is the one worth
#  saying out loud: the plan names it as the corrector's engine, but
#  Source/DSP/RealtimePitchShifter.h shifts one frame at a time and the library
#  works one BLOCK at a time, so adopting it is a restructure of the frame loop
#  rather than a swap. Linking a library the code cannot call yet is how the
#  eighteen got there.
# ------------------------------------------------------------------------------
target_link_libraries(first
    PRIVATE
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_audio_devices
        juce::juce_cryptography
        juce::juce_dsp
        juce::juce_gui_extra
        juce::juce_opengl
        chowdsp::chowdsp_math
        chowdsp::chowdsp_simd
        melatonin_inspector
        melatonin_blur
        foleys::foleys_gui_magic
        xsimd
        readerwriterqueue
        ebur128
        pocketfft
        RTNeural
        nlohmann_json
        glm
        dattorro_verb
        dr_libs
        signalsmith-stretch
        PluginResources
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ------------------------------------------------------------------------------
#  The two GPU abstraction layers.
#
#  ONE PER BUILD. sokol_gfx and bgfx are both GPU abstraction layers - each owns
#  a device, a surface and a frame - so a binary that linked both would have two
#  owners of one window. J37_RENDER_BACKEND picks one, exactly as it picks
#  Vulkan or Metal, and the other is not compiled at all.
#
#  sokol_gfx is header-only: the implementation is the SokolGfxImpl.cpp entry in
#  target_sources, and what the link line carries is the include path. bgfx is a
#  real library and its fetch/configure lives in j37_setup_graphics_backend
#  (cmake/J37Dependencies.cmake), which is where the pinned bgfx.cmake revision
#  and its build options are.
# ------------------------------------------------------------------------------
if(J37_RENDER_BACKEND STREQUAL "SOKOL")
    target_link_libraries(first PRIVATE sokol_gfx)
elseif(J37_RENDER_BACKEND STREQUAL "BGFX")
    j37_setup_graphics_backend(first)
    include(cmake/BgfxShaderGen.cmake)
    if(J37_BGFX_SHADERS_AVAILABLE)
        list(APPEND J37_NATIVE_RENDER_DEFINITIONS J37_NATIVE_BGFX=1)
    endif()
endif()

# ------------------------------------------------------------------------------
#  Vendor vector libraries: wire what was found by cmake/J37VendorLibraries.cmake
#  to the target. Both are additive accelerators; see that file for the detail.
# ------------------------------------------------------------------------------
j37_apply_vendor_libraries(first)

# ------------------------------------------------------------------------------
#  The second .nam backend: NeuralAmpModelerCore + Eigen.
#
#  The target, the sources and the option are declared in
#  cmake/J37Dependencies.cmake; what is wired here is what the plugin sees - the
#  link line, the include paths the namcore target carries, and the macro
#  Source/DSP/OptionalLibraries.h probes. One line of CMake because the stage
#  already had the seam: Source/DSP/NamBackend.h is compiled only when the macro
#  is 1, and the plugin's own code does not branch on it at all.
#
#  ON by default, because the gate it arrived with - "measured before it is the
#  default" - has been measured: tests/neural/run_bench.sh prints 14.5 % of one
#  48 kHz core per mono channel for a 16-channel WaveNet and 2.8 % for an LSTM
#  on NAM Core, paid only while a model is loaded. `-DJ37_NAMCORE=OFF` drops
#  the .nam engine entirely -- every .nam file is refused, LSTM included;
#  RTNeural's own JSON format still loads. See the block in J37Dependencies.
# ------------------------------------------------------------------------------
if(J37_NAMCORE)
    target_link_libraries(first PRIVATE namcore)
    target_compile_definitions(first PRIVATE J37_NAMCORE=1)

    #  The one source that has to exist because of HOW the plugin is linked, not
    #  because of what it does. `first` is a STATIC library (libMiBoX_SharedCode.a)
    #  and the VST3/CLAP wrappers scan that archive, so every NAM Core object
    #  that only carries a file-scope registration - no symbol anyone names - is
    #  pruned before its initialiser can run. This translation unit takes the
    #  address of each architecture's config parser, which gives the linker a
    #  reference to resolve and keeps the registry populated. See the file's own
    #  header comment and keepNamCoreArchitecturesLinked() in Source/DSP/
    #  NamBackend.h; without it every valid .nam loads as INVALID MODEL.
    target_sources(first PRIVATE Source/DSP/NamCoreRegistration.cpp)
endif()

# ------------------------------------------------------------------------------
#  The shaper's tanh: the one switch in this build that changes the rendered
#  audio, and the only place a library is wired to the engine by a macro.
#
#  ON by default, deliberately. Source/DSP/HotPathMath.h's j37Tanh is the single
#  call that every saturation curve in Source/DSP/SaturationCore.h runs, and this
#  option is what makes it xsimd's batch kernel instead of std::tanh: measured
#  through tests/dsp/run_bench.sh (the same translation unit built both ways,
#  section 6 of the log) at ~2.4 ns per call against std::tanh's ~6.7 ns, which
#  makes the whole saturation core about 1.5x cheaper - ~42 us to ~28 us per 512
#  frame block on the machine that measured it.
#
#  It was OFF while the seam was unproven, and what changed the default was not a
#  preference. tests/dsp/simd_tanh_test.cpp now builds all three shapes (flag
#  with xsimd, flag without it, and neither) and compares their curve digests,
#  so "the switch reaches the audio" is a claim a build checks rather than a
#  comment that hopes, and the branch cannot rot into the no-op it once was (it
#  called xsimd::tanh on a float, which IS std::tanh). The curve it reaches is a
#  DIFFERENT one - 1.19e-7 absolute at worst - and that number is the whole
#  argument: far below audibility for a stage that is generating harmonics on
#  purpose, against a 1.5x cost on the path every sample crosses. That is the
#  listening decision this build has now made, and the OFF shape is one flag
#  away rather than the other way round.
#
#  -DJ37_USE_SIMD_TANH=OFF is the documented way back to std::tanh bit for bit:
#  it is the shape tests/dsp/run_bench.sh measures first, and the shape the
#  three-way tanh harness compares the other two against. xsimd is already on the
#  plugin's include path - it is fetched into ThirdParty/ and linked as
#  chowdsp::chowdsp_simd - so this option only has to define the macro the seam
#  reads.
# ------------------------------------------------------------------------------
option(J37_USE_SIMD_TANH
    "Run the shaper's tanh through xsimd's batch kernel instead of std::tanh (the default; OFF restores std::tanh at a ~1.5x shaper cost)"
    ON)

if(J37_USE_SIMD_TANH)
    target_compile_definitions(first PRIVATE J37_USE_SIMD_TANH=1)
endif()
# J37_HAS_XSIMD is automatically set by CMake when xsimd is found; the code in HotPathMath.h uses it directly

# ------------------------------------------------------------------------------
#  The corrector's engine: OFF by default, deliberately, and this is the second
#  switch in the build that changes the rendered audio.
#
#  Source/DSP/CorrectorStage.h has two engines behind one interface. The default
#  is the granular shifter the plugin has always corrected with: one period of
#  latency, inaudible when AUTOTUNE is off, and no latency reported because the
#  plugin has never reported one. The option swaps in signalsmith-stretch, a phase
#  vocoder that renders the correction with a whole analysis window and is handed
#  whole blocks.
#
#  What that measures, from tests/pitch, which builds BOTH shapes of the same file
#  and prints these numbers on every run:
#
#    latency      1216 frames at 48 kHz (25 ms) against the shifter's one period.
#                 The plugin reports it while AUTOTUNE is engaged - see
#                 publishReportedLatency - so it is not hidden, but it is in the
#                 monitoring path and a performer feels it.
#    duration     100 ms of note comes back 103 ms at ratio 1.0293 where a
#                 resampler would answer 97 ms. This is the vocoder's real win:
#                 the correction no longer shortens the note it corrects.
#    pitch        a few percent wide of the ratio it is handed, and the error is a
#                 property of the analysis window: 15 cents at 1.0595x and 56 at
#                 0.9439x with this stage's 20 ms window, within a cent with a 60 ms
#                 one. The granular shifter reads under a cent at every ratio on a
#                 stationary tone. So the engine that is accurate to a couple of
#                 cents costs one period of latency and the one that is accurate to
#                 a few percent costs a window of it - and since AUTOTUNE's whole
#                 job is moving a note by less than the dead zone's +-10 cents, an
#                 engine that is 56 cents wide of a 5.7 % correction is correcting
#                 with its own error on top. That is why it is OFF, and the option
#                 is here for the work that would earn it: a longer window and the
#                 latency it brings, or a phase-locking configuration.
#
#  So the default is the shifter, the option is there for the work that would make
#  the vocoder the better engine (a phase-locking configuration, or a longer
#  window and the latency that comes with it), and the harness measures both rather
#  than describing either. The library is on the link line either way, because the
#  stage includes its header under this flag - which is what makes the flag, rather
#  than the include path, the thing that decides.
# ------------------------------------------------------------------------------
option(J37_CORRECTOR_USE_STRETCH
    "Correct with signalsmith-stretch's phase vocoder instead of the granular shifter (adds 1216 frames of reported latency at 48 kHz; measured up to 56 cents of its own error at a 20 ms window)"
    OFF)

if(J37_CORRECTOR_USE_STRETCH)
    target_compile_definitions(first PRIVATE J37_CORRECTOR_USE_STRETCH=1)
endif()

# ------------------------------------------------------------------------------
#  Compile definitions
#
#  JUCE_VST3_CAN_REPLACE_VST2 and JUCE_STRICT_REFCOUNTEDPOINTER were both set in
#  the Projucer project, so they are kept for behavioural parity.
#
#  The web browser and CURL integration are switched off deliberately: the
#  plugin does not use them, and leaving them on adds build dependencies for
#  nothing.
# ------------------------------------------------------------------------------
target_compile_definitions(first PUBLIC
    ${J37_RENDER_DEFINITIONS}
    ${J37_NATIVE_RENDER_DEFINITIONS}
    $<$<AND:$<BOOL:${WIN32}>,$<STREQUAL:${J37_RENDER_BACKEND},VULKAN>>:VK_USE_PLATFORM_WIN32_KHR=1>
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)

# ------------------------------------------------------------------------------
#  Build identity. See cmake/J37BuildIdentity.cmake.
# ------------------------------------------------------------------------------
include(J37BuildIdentity)
j37_apply_build_identity(first)

# ------------------------------------------------------------------------------
#  Platform specifics. See cmake/J37Platform.cmake.
# ------------------------------------------------------------------------------
include(J37Platform)
j37_apply_windows_settings(first)

# ------------------------------------------------------------------------------
#  Android. See cmake/J37Platform.cmake (j37_apply_android_settings) for the
#  detail; the short version is that CMake cannot host an Android app - Gradle
#  owns the APK, the manifest, the resources and the signing - so CMake builds
#  the plugin's Standalone wrapper as a shared library into a Gradle project
#  skeleton, and Gradle does everything a phone needs around it.
# ------------------------------------------------------------------------------
j37_apply_android_settings(first)

#  LTO off for CI-speed builds, on every platform. See cmake/J37Platform.cmake;
#  -DJ37_FAST_CI_BUILD=OFF is what a distributable build wants.
j37_apply_fast_build_settings(first)

# ------------------------------------------------------------------------------
#  The CMake test harnesses.
#
#  The two executables that link the shipping plugin - the processor boundary
#  harness and the one-audible-test-per-parameter harness - are described in
#  tests/CMakeLists.txt and are built in a build directory of their own:
#
#    cmake -S . -B build-tests -DJ37_BUILD_TESTS=ON
#
#  This option is the whole switch. A plugin build - build/, build-rel/, the
#  cpp23 and cpp26 builds - leaves it OFF, so it neither configures the tests nor
#  builds them, and nothing test-shaped ends up in the plugin's build tree.
#
#  `enable_testing()` has to stay HERE rather than in tests/, because CTest looks
#  for its test file in the build directory's top level.
# ------------------------------------------------------------------------------
if(J37_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# ------------------------------------------------------------------------------
#  Summary
# ------------------------------------------------------------------------------
message(STATUS "")
message(STATUS "MiBoX (first) ${PROJECT_VERSION}")
message(STATUS "  JUCE        : ${CMAKE_CURRENT_SOURCE_DIR}/JUCE")
message(STATUS "  System      : ${CMAKE_SYSTEM_NAME}")
message(STATUS "  Generator   : ${CMAKE_GENERATOR}")
message(STATUS "  Build type  : ${CMAKE_BUILD_TYPE}")
message(STATUS "  Renderer    : requested ${J37_RENDER_BACKEND}")
message(STATUS "  Build commit: ${J37_BUILD_COMMIT}")
if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    message(STATUS "  Archs       : ${CMAKE_OSX_ARCHITECTURES}")
    message(STATUS "  macOS floor : ${CMAKE_OSX_DEPLOYMENT_TARGET}")
    message(STATUS "  Formats     : VST3, CLAP")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Android")
    message(STATUS "  Formats     : Standalone")
else()
    message(STATUS "  Formats     : VST3, CLAP")
endif()
message(STATUS "  Libraries   : chowdsp_utils, melatonin_inspector, melatonin_blur, foleys_gui_magic, xsimd")
message(STATUS "                clap-juce-extensions (CLAP wrapper - JUCE has no CLAP format)")
message(STATUS "                signalsmith-stretch, fftconvolver,")
message(STATUS "                imgui, iPlug2 (source only)")
message(STATUS "                chowcentaur, vcv_prototype, soundpipe, aubio (source only)")
message(STATUS "                farbot, readerwriterqueue, kissfft, pocketfft, yasio, dywapitchtrack, pffft")
message(STATUS "                RTNeural (neural inference, used by the DYNAMICS tab), dr_libs,")
message(STATUS "                yin_pitch, pitch_detector (MPM), dattorro_verb, sndfile")
message(STATUS "                nlohmann_json (header only)")
if(J37_NAMCORE)
    message(STATUS "                NeuralAmpModelerCore + Eigen (.nam backend: LSTM/WaveNet/ConvNet)")
else()
    message(STATUS "                NeuralAmpModelerCore OFF (-DJ37_NAMCORE=OFF: no .nam support)")
endif()
message(STATUS "                q_dsp, sokol_gfx, glm (header only)")
message(STATUS "                Selectable graphics: SOKOL or BGFX (one per build, via J37_RENDER_BACKEND)")
message(STATUS "                Cable-only graphics: wgpu-native, Dawn (in j37_setup_graphics_backend, not a backend value)")
message(STATUS "                transdes, whetstone, multiband-transient-shaper (source only)")
message(STATUS "                juce_opengl_3d: no such JUCE module, see cmake/J37Dependencies.cmake")
if(J37_HAVE_VDSP)
    message(STATUS "  Vector libs : Apple vDSP (Accelerate) - JUCE's own FFT path, on by default")
elseif(APPLE)
    message(STATUS "  Vector libs : Apple vDSP NOT found - portable paths only")
else()
    message(STATUS "  Vector libs : Apple vDSP (Apple only, not this platform)")
endif()
if(J37_HAVE_IPP)
    message(STATUS "                Intel IPP found: ${J37_IPP_HOW}")
    if(J37_IPP_LINKING_MODEL)
        message(STATUS "                Intel IPP FFT: ${J37_IPP_LINKING_MODEL} - JUCE's FFT engine is Intel's")
    else()
        message(STATUS "                Intel IPP FFT: NOT wired - ${J37_IPP_UNWIRED}")
    endif()
elseif(J37_ENABLE_IPP)
    message(STATUS "                Intel IPP not installed - portable paths only")
else()
    message(STATUS "                Intel IPP disabled by J37_ENABLE_IPP=OFF")
endif()
if(J37_HAVE_ARMPL)
    message(STATUS "                ArmPL found: ${J37_ARMPL_HOW} - the spectrum analyser's FFT is ArmPL's")
elseif(J37_ENABLE_ARMPL)
    message(STATUS "                ArmPL not installed - the spectrum analyser uses pocketfft")
else()
    message(STATUS "                ArmPL disabled by J37_ENABLE_ARMPL=OFF")
endif()
if(J37_USE_SIMD_TANH OR J37_HAS_XSIMD)
    message(STATUS "  Shaper tanh : xsimd's batch kernel (default when xsimd available - ~1.5x faster, ~1e-7 curve difference)")
else()
    message(STATUS "  Shaper tanh : std::tanh (xsimd not configured in this build)")
endif()
if(J37_CORRECTOR_USE_STRETCH)
    message(STATUS "  Corrector   : signalsmith-stretch (J37_CORRECTOR_USE_STRETCH=ON - 25 ms of reported latency at 48 kHz)")
else()
    message(STATUS "  Corrector   : the granular shifter (-DJ37_CORRECTOR_USE_STRETCH=ON for the vocoder)")
endif()
if(J37_BUILD_TESTS)
    message(STATUS "  Dev tests   : ON  (Catch2, nanobench)")
else()
    message(STATUS "  Dev tests   : OFF (-DJ37_BUILD_TESTS=ON to enable Catch2 + nanobench)")
endif()
message(STATUS "")
message(STATUS "Artifacts land in: ${CMAKE_BINARY_DIR}")
message(STATUS "To install into the user plugin folders, configure with")
message(STATUS "  -DCOPY_PLUGIN_AFTER_BUILD=TRUE")
message(STATUS "")
