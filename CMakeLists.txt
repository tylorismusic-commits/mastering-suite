cmake_minimum_required(VERSION 3.16)
# The wrappers take their bundle version from PROJECT_VERSION and the plug-in
# reports src/version.hpp, so read the header here and keep one source of
# truth.  A hard-coded project version left the AU/VST3 announcing the previous
# release after a bump, which is also what makes a host keep its cached copy.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/src/version.hpp" _suite_version_line
     REGEX "(kVersion[ \t]*=[ \t]*\"|_VERSION[ \t]+\")")
string(REGEX MATCH "([0-9]+)\\.([0-9]+)\\.([0-9]+)" _suite_version
       "${_suite_version_line}")
if(NOT _suite_version)
  message(FATAL_ERROR "could not read the version from src/version.hpp")
endif()
project(mastering_suite VERSION ${CMAKE_MATCH_1}.${CMAKE_MATCH_2}.${CMAKE_MATCH_3} LANGUAGES C CXX)


set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
include(GNUInstallDirs)

set(CLAP_DIR "${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_LIBDIR}/clap"
    CACHE PATH "Directory where CLAP bundles are installed")
set(LV2_DIR "${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_LIBDIR}/lv2"
    CACHE PATH "Directory where LV2 bundles are installed")

find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)
pkg_check_modules(CAIRO REQUIRED IMPORTED_TARGET cairo)
pkg_check_modules(FREETYPE REQUIRED IMPORTED_TARGET freetype2)
option(SUITE_NO_X11 "Skip X11 editor targets (portable subset)" OFF)
if(APPLE OR SUITE_NO_X11)
  set(SUITE_X11 OFF)
else()
  pkg_check_modules(X11 REQUIRED IMPORTED_TARGET x11)
  set(SUITE_X11 ON)
endif()
if(NOT APPLE)
  pkg_check_modules(LV2 REQUIRED IMPORTED_TARGET lv2)
  pkg_check_modules(LILV QUIET IMPORTED_TARGET lilv-0)
endif()

set(HEARTH_DSP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/hearth-dsp"
    CACHE PATH "Path to the hearth-dsp checkout")
if(NOT EXISTS "${HEARTH_DSP_DIR}/include/hdsp/hdsp.hpp")
  message(FATAL_ERROR "hearth-dsp not found at ${HEARTH_DSP_DIR}")
endif()
include_directories("${CMAKE_CURRENT_SOURCE_DIR}/src"
                    "${HEARTH_DSP_DIR}/include")

# ---------------------------------------------------------------------------
# libebur128 is vendored so the shipped binaries have no separate runtime
# dependency for loudness metering.  MIT licensed; see third_party.
# ---------------------------------------------------------------------------
add_library(mastering_ebur128 STATIC
  third_party/libebur128/ebur128.c)
target_include_directories(mastering_ebur128 PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/third_party/libebur128"
  "${CMAKE_CURRENT_SOURCE_DIR}/third_party/libebur128/queue")
set_target_properties(mastering_ebur128 PROPERTIES
  POSITION_INDEPENDENT_CODE ON
  C_VISIBILITY_PRESET hidden)
find_library(MATH_LIBRARY m)
if(MATH_LIBRARY)
  target_link_libraries(mastering_ebur128 PUBLIC ${MATH_LIBRARY})
endif()

enable_testing()

add_library(mastering_ui src/ui/panel.cpp)
target_link_libraries(mastering_ui PUBLIC PkgConfig::CAIRO PkgConfig::FREETYPE)
target_compile_features(mastering_ui PUBLIC cxx_std_17)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(mastering_ui PRIVATE -Wall -Wextra)
endif()

add_executable(mastering_preview test/ui_preview.cpp)
target_link_libraries(mastering_preview PRIVATE mastering_ui)
target_compile_features(mastering_preview PRIVATE cxx_std_17)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(mastering_preview PRIVATE -Wall -Wextra)
endif()

# ---------------------------------------------------------------------------
# CLAP plugin: fixed mastering chain and cairo editor (X11 on Linux, Cocoa on
# macOS).
# ---------------------------------------------------------------------------
set(MASTERING_RESOURCE_FILES
  "${CMAKE_SOURCE_DIR}/assets/fonts/Jost-ExtraBold.ttf"
  "${CMAKE_SOURCE_DIR}/assets/fonts/OFL.txt"
  "${CMAKE_SOURCE_DIR}/LICENSE"
  "${CMAKE_SOURCE_DIR}/THIRD_PARTY_NOTICES.md")

if(APPLE)
enable_language(OBJCXX)
add_library(mastering MODULE
  src/clap/mastering_clap.cpp
  src/ui/panel.cpp
  src/ui/cocoa_view.mm)
target_include_directories(mastering PRIVATE
  "${CMAKE_SOURCE_DIR}/src"
  "${CMAKE_SOURCE_DIR}/third_party/clap/include"
  ${CAIRO_INCLUDE_DIRS})
target_compile_definitions(mastering PRIVATE SUITE_MACOS_COCOA=1)
target_compile_options(mastering PRIVATE -fobjc-arc)
target_link_libraries(mastering PRIVATE
  PkgConfig::CAIRO PkgConfig::FREETYPE
  "-framework Cocoa" "-framework CoreGraphics" "-framework QuartzCore"
  mastering_ebur128 Threads::Threads ${CMAKE_DL_LIBS})
target_compile_features(mastering PRIVATE cxx_std_17)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(mastering PRIVATE -Wall -Wextra -fvisibility=hidden)
endif()
set_target_properties(mastering PROPERTIES
  PREFIX ""
  OUTPUT_NAME "MasteringSuite"
  SUFFIX ".dylib"
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/macos")

set(MASTERING_CLAP_BUNDLE "${CMAKE_BINARY_DIR}/clap/MasteringSuite.clap")
find_program(DYLIBBUNDLER dylibbundler)
add_custom_target(mastering_bundle ALL
  COMMAND ${CMAKE_COMMAND} -E remove_directory "${MASTERING_CLAP_BUNDLE}"
  COMMAND ${CMAKE_COMMAND} -E make_directory
          "${MASTERING_CLAP_BUNDLE}/Contents/MacOS"
  COMMAND ${CMAKE_COMMAND} -E copy
          "$<TARGET_FILE:mastering>"
          "${MASTERING_CLAP_BUNDLE}/Contents/MacOS/MasteringSuite"
  COMMAND ${CMAKE_COMMAND} -E copy
          "${CMAKE_SOURCE_DIR}/packaging/macos/Info.plist"
          "${MASTERING_CLAP_BUNDLE}/Contents/Info.plist"
  COMMAND ${CMAKE_COMMAND} -E make_directory
          "${MASTERING_CLAP_BUNDLE}/Contents/Resources/MasteringSuite.resources"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${MASTERING_RESOURCE_FILES}
          "${MASTERING_CLAP_BUNDLE}/Contents/Resources/MasteringSuite.resources/"
  DEPENDS mastering ${MASTERING_RESOURCE_FILES})
if(DYLIBBUNDLER)
  add_custom_command(TARGET mastering_bundle POST_BUILD
    COMMAND "${DYLIBBUNDLER}" -od -b
            -x "${MASTERING_CLAP_BUNDLE}/Contents/MacOS/MasteringSuite"
            -d "${MASTERING_CLAP_BUNDLE}/Contents/Frameworks"
            -p "@loader_path/../Frameworks")
endif()
# ---------------------------------------------------------------------------
# VST3 and AUv2 projections of the same CLAP (clap-wrapper)
#
# Both wrappers load the .clap we just built from their own Contents/PlugIns,
# so the bundles stay self-contained: no copy of the plug-in has to be
# installed for the wrapper to work.
# ---------------------------------------------------------------------------
set(CLAP_WRAPPER_DOWNLOAD_DEPENDENCIES ON)
add_subdirectory(third_party/clap-wrapper EXCLUDE_FROM_ALL)

set(MASTERING_VST3_BUNDLE "${CMAKE_BINARY_DIR}/vst3/MasteringSuite.vst3")
set(MASTERING_AUV2_BUNDLE "${CMAKE_BINARY_DIR}/au/MasteringSuite.component")

add_library(mastering_vst3 MODULE)
add_dependencies(mastering_vst3 mastering_bundle)
target_add_vst3_wrapper(TARGET mastering_vst3
  OUTPUT_NAME "MasteringSuite"
  BUNDLE_IDENTIFIER "com.tylorismusic.masteringsuite"
  BUNDLE_VERSION "${PROJECT_VERSION}"
  ASSET_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/vst3"
  MACOS_EMBEDDED_CLAP_LOCATION "${MASTERING_CLAP_BUNDLE}")

add_library(mastering_auv2 MODULE)
add_dependencies(mastering_auv2 mastering_bundle)
target_add_auv2_wrapper(TARGET mastering_auv2
  OUTPUT_NAME "MasteringSuite"
  BUNDLE_IDENTIFIER "com.tylorismusic.masteringsuite"
  BUNDLE_VERSION "${PROJECT_VERSION}"
  MANUFACTURER_NAME "tylorismusic"
  MANUFACTURER_CODE "Tylr"
  SUBTYPE_CODE "MsSu"
  INSTRUMENT_TYPE "aufx"
  MACOS_EMBEDDED_CLAP_LOCATION "${MASTERING_CLAP_BUNDLE}")
# The AUv2 build helper loads the CLAP bundle to read its metadata, and
# clap-wrapper only orders it after the CLAP library -- not after our bundle
# target, whose POST_BUILD runs dylibbundler over the same bundle.  Without
# this the helper can dlopen a bundle that is being rewritten (SIGSEGV).
add_dependencies(mastering_auv2-build-helper mastering_bundle)
set_target_properties(mastering_auv2 PROPERTIES
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/au")

# The wrapper generates Contents/Info.plist with its AudioComponents entry at
# build time and copies it PRE_BUILD, but CMake writes its own default bundle
# plist when the wrapper links -- and only then.  A build where the CLAP
# changed but the wrapper did not relink kept whatever plist happened to be
# there, which is how a component ends up registered nowhere.  An always-run
# target installs the generated plist after every build; the signing targets
# depend on it, so the signature covers it.
add_custom_target(mastering_auv2_plist ALL
  COMMAND ${CMAKE_COMMAND} -E copy
          "${CMAKE_BINARY_DIR}/mastering_auv2-build-helper-output/auv2_Info.plist"
          "$<TARGET_BUNDLE_DIR:mastering_auv2>/Contents/Info.plist"
  COMMENT "Installing the generated AUv2 Info.plist"
  DEPENDS mastering_auv2)

# Embedding the CLAP happens PRE_BUILD, which invalidates any signature the
# wrapper had, so re-sign the finished bundles.
find_program(CODESIGN codesign)
if(CODESIGN)
  add_custom_target(mastering_vst3_sign ALL
    COMMAND "${CODESIGN}" --force --deep --sign - "${MASTERING_VST3_BUNDLE}"
    COMMENT "Ad-hoc signing ${MASTERING_VST3_BUNDLE}"
    DEPENDS mastering_vst3
    VERBATIM)
  add_custom_target(mastering_auv2_sign ALL
    COMMAND "${CODESIGN}" --force --deep --sign - "${MASTERING_AUV2_BUNDLE}"
    COMMENT "Ad-hoc signing ${MASTERING_AUV2_BUNDLE}"
    DEPENDS mastering_auv2
    VERBATIM)
  add_dependencies(mastering_auv2_sign mastering_auv2_plist)

# clap-wrapper embeds the CLAP and reads its metadata in PRE_BUILD steps, and
# add_dependencies only *orders* the build -- it does not re-link the wrapper
# when the CLAP changes.  A build that changed only the CLAP therefore kept the
# previously embedded copy: the .clap was new but the AU/VST3 still loaded the
# old plug-in (and reported the old version).  Touching a source that both
# wrappers compile forces a re-link, which re-runs the embed and the metadata
# helper.  The cost is one small compile and link per build.
file(WRITE "${CMAKE_BINARY_DIR}/wrapper_stamp.cpp" "// wrapper build stamp\n")
add_custom_target(mastering_wrapper_stamp ALL
  COMMAND ${CMAKE_COMMAND} -E touch "${CMAKE_BINARY_DIR}/wrapper_stamp.cpp"
  COMMENT "Stamping the wrapper rebuild")
foreach(_wrapper mastering_vst3 mastering_auv2)
  target_sources(${_wrapper} PRIVATE "${CMAKE_BINARY_DIR}/wrapper_stamp.cpp")
  add_dependencies(${_wrapper} mastering_wrapper_stamp)
endforeach()
endif()

install(DIRECTORY "${MASTERING_CLAP_BUNDLE}" DESTINATION "${CLAP_DIR}")
elseif(SUITE_X11)
add_library(mastering MODULE
  src/clap/mastering_clap.cpp
  src/ui/panel.cpp)
target_include_directories(mastering PRIVATE
  "${CMAKE_SOURCE_DIR}/src"
  "${CMAKE_SOURCE_DIR}/third_party/clap/include")
target_link_libraries(mastering PRIVATE
  PkgConfig::CAIRO PkgConfig::FREETYPE PkgConfig::X11 mastering_ebur128
  Threads::Threads ${CMAKE_DL_LIBS})
target_compile_features(mastering PRIVATE cxx_std_17)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(mastering PRIVATE -Wall -Wextra -fvisibility=hidden)
endif()
set_target_properties(mastering PROPERTIES
  PREFIX ""
  OUTPUT_NAME "MasteringSuite"
  SUFFIX ".clap"
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/clap")

add_custom_target(mastering_bundle ALL
  COMMAND ${CMAKE_COMMAND} -E make_directory
          "${CMAKE_BINARY_DIR}/clap/MasteringSuite.resources"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${MASTERING_RESOURCE_FILES}
          "${CMAKE_BINARY_DIR}/clap/MasteringSuite.resources/"
  DEPENDS mastering ${MASTERING_RESOURCE_FILES})

install(TARGETS mastering LIBRARY DESTINATION "${CLAP_DIR}")
install(FILES ${MASTERING_RESOURCE_FILES}
        DESTINATION "${CLAP_DIR}/MasteringSuite.resources")
endif()  # SUITE_X11

# ---------------------------------------------------------------------------
# LV2 plugin: same DSP and panel, plus the LV2 UI and generated TTL.
# Linux only; macOS ships CLAP, VST3 and AU.
# ---------------------------------------------------------------------------
if(NOT APPLE)
set(LV2_BUNDLE_DIR "${CMAKE_BINARY_DIR}/lv2/mastering-suite.lv2")

add_library(mastering_lv2 MODULE src/mastering_lv2.cpp)
target_include_directories(mastering_lv2 PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(mastering_lv2 PRIVATE PkgConfig::LV2 mastering_ebur128)
target_compile_features(mastering_lv2 PRIVATE cxx_std_17)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(mastering_lv2 PRIVATE -Wall -Wextra -fvisibility=hidden)
endif()
set_target_properties(mastering_lv2 PROPERTIES
  PREFIX ""
  OUTPUT_NAME "mastering_suite"
  LIBRARY_OUTPUT_DIRECTORY "${LV2_BUNDLE_DIR}")

if(SUITE_X11)
add_library(mastering_lv2_ui MODULE src/ui/lv2_ui.cpp src/ui/panel.cpp)
target_include_directories(mastering_lv2_ui PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(mastering_lv2_ui PRIVATE
  PkgConfig::CAIRO PkgConfig::FREETYPE PkgConfig::X11 PkgConfig::LV2
  Threads::Threads)
target_compile_features(mastering_lv2_ui PRIVATE cxx_std_17)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(mastering_lv2_ui PRIVATE -Wall -Wextra
    -fvisibility=hidden)
endif()
set_target_properties(mastering_lv2_ui PROPERTIES
  PREFIX ""
  OUTPUT_NAME "mastering_suite_ui"
  LIBRARY_OUTPUT_DIRECTORY "${LV2_BUNDLE_DIR}")
endif()  # SUITE_X11

set(MASTERING_LV2_BUNDLE_DEPS mastering_lv2)
if(SUITE_X11)
  list(APPEND MASTERING_LV2_BUNDLE_DEPS mastering_lv2_ui)
endif()

add_custom_target(mastering_lv2_bundle ALL
  COMMAND ${CMAKE_COMMAND} -E make_directory "${LV2_BUNDLE_DIR}"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          "${CMAKE_SOURCE_DIR}/lv2/manifest.ttl"
          "${CMAKE_SOURCE_DIR}/lv2/mastering-suite.ttl"
          "${CMAKE_SOURCE_DIR}/lv2/presets.ttl"
          "${CMAKE_SOURCE_DIR}/assets/fonts/Jost-ExtraBold.ttf"
          "${CMAKE_SOURCE_DIR}/assets/fonts/OFL.txt"
          "${CMAKE_SOURCE_DIR}/LICENSE"
          "${CMAKE_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
          "${LV2_BUNDLE_DIR}/"
  DEPENDS ${MASTERING_LV2_BUNDLE_DEPS})

install(TARGETS mastering_lv2
        LIBRARY DESTINATION "${LV2_DIR}/mastering-suite.lv2")
if(SUITE_X11)
  install(TARGETS mastering_lv2_ui
          LIBRARY DESTINATION "${LV2_DIR}/mastering-suite.lv2")
endif()
install(FILES
  lv2/manifest.ttl
  lv2/mastering-suite.ttl
  lv2/presets.ttl
  assets/fonts/Jost-ExtraBold.ttf
  assets/fonts/OFL.txt
  LICENSE
  THIRD_PARTY_NOTICES.md
  DESTINATION "${LV2_DIR}/mastering-suite.lv2")
endif()  # NOT APPLE

# ---------------------------------------------------------------------------
# Metadata generator: emits lv2/*.ttl from src/params.hpp and src/presets.hpp.
# The test fails if the committed TTL files are stale.
# ---------------------------------------------------------------------------
add_executable(mastering_ttl_gen tools/gen_ttl.cpp)
target_include_directories(mastering_ttl_gen PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_compile_features(mastering_ttl_gen PRIVATE cxx_std_17)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(mastering_ttl_gen PRIVATE -Wall -Wextra)
endif()
add_test(NAME mastering_ttl
  COMMAND mastering_ttl_gen --check --root "${CMAKE_SOURCE_DIR}")

# ---------------------------------------------------------------------------
# Release bundles: CLAP, LV2, and a combined Linux tarball.
# ---------------------------------------------------------------------------
if(SUITE_X11)
add_custom_target(dist-clap
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/dist"
  COMMAND ${CMAKE_COMMAND} -E tar czf
          "${CMAKE_BINARY_DIR}/dist/MasteringSuite-${PROJECT_VERSION}-clap.tar.gz"
          MasteringSuite.clap MasteringSuite.resources
  WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/clap"
  DEPENDS mastering_bundle
  COMMENT "Packing MasteringSuite-${PROJECT_VERSION} CLAP")
endif()  # SUITE_X11

if(NOT APPLE)
add_custom_target(dist-lv2
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/dist"
  COMMAND ${CMAKE_COMMAND} -E tar czf
          "${CMAKE_BINARY_DIR}/dist/mastering-suite-${PROJECT_VERSION}-lv2.tar.gz"
          mastering-suite.lv2
  WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/lv2"
  DEPENDS mastering_lv2_bundle
  COMMENT "Packing MasteringSuite-${PROJECT_VERSION} LV2")
endif()  # NOT APPLE

if(SUITE_X11)
add_custom_target(dist
  COMMAND ${CMAKE_COMMAND} -E remove_directory
          "${CMAKE_BINARY_DIR}/dist/stage"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/dist/stage"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          "${CMAKE_BINARY_DIR}/clap/MasteringSuite.clap"
          "${CMAKE_BINARY_DIR}/dist/stage/"
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          "${CMAKE_BINARY_DIR}/clap/MasteringSuite.resources"
          "${CMAKE_BINARY_DIR}/dist/stage/MasteringSuite.resources"
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          "${LV2_BUNDLE_DIR}"
          "${CMAKE_BINARY_DIR}/dist/stage/mastering-suite.lv2"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          "${CMAKE_SOURCE_DIR}/LICENSE"
          "${CMAKE_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
          "${CMAKE_SOURCE_DIR}/README.md"
          "${CMAKE_BINARY_DIR}/dist/stage/"
  COMMAND ${CMAKE_COMMAND} -E chdir "${CMAKE_BINARY_DIR}/dist/stage"
          ${CMAKE_COMMAND} -E tar czf
          "${CMAKE_BINARY_DIR}/dist/MasteringSuite-${PROJECT_VERSION}-linux-x86_64.tar.gz"
          MasteringSuite.clap MasteringSuite.resources mastering-suite.lv2
          LICENSE THIRD_PARTY_NOTICES.md README.md
  DEPENDS mastering_bundle mastering_lv2_bundle
  COMMENT "Packing MasteringSuite-${PROJECT_VERSION} Linux bundle")
endif()  # SUITE_X11

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
find_program(XVFB_RUN xvfb-run)
find_library(XTST_LIBRARY Xtst)
if(SUITE_X11)
add_executable(mastering_clap_host_test test/clap_host_test.cpp)
target_include_directories(mastering_clap_host_test PRIVATE
  "${CMAKE_SOURCE_DIR}/src" "${CMAKE_SOURCE_DIR}/third_party/clap/include")
target_link_libraries(mastering_clap_host_test PRIVATE PkgConfig::X11
  ${CMAKE_DL_LIBS})
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(mastering_clap_host_test PRIVATE -Wall -Wextra)
endif()
if(XTST_LIBRARY)
  target_link_libraries(mastering_clap_host_test PRIVATE ${XTST_LIBRARY})
endif()
add_dependencies(mastering_clap_host_test mastering_bundle)
if(XVFB_RUN)
  add_test(NAME mastering_clap_host
    COMMAND "${XVFB_RUN}" -a -s "-screen 0 1600x1000x24"
      "$<TARGET_FILE:mastering_clap_host_test>"
      "${CMAKE_BINARY_DIR}/clap/MasteringSuite.clap")
else()
  add_test(NAME mastering_clap_host
    COMMAND mastering_clap_host_test "${CMAKE_BINARY_DIR}/clap/MasteringSuite.clap")
endif()

add_executable(mastering_embedded_test test/test_embedded.cpp)
target_include_directories(mastering_embedded_test PRIVATE
  "${CMAKE_SOURCE_DIR}/src" "${CMAKE_SOURCE_DIR}/third_party/clap/include")
target_link_libraries(mastering_embedded_test PRIVATE
  PkgConfig::CAIRO PkgConfig::FREETYPE ${CMAKE_DL_LIBS})
target_compile_features(mastering_embedded_test PRIVATE cxx_std_17)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(mastering_embedded_test PRIVATE -Wall -Wextra)
endif()
add_dependencies(mastering_embedded_test mastering_bundle)
add_test(NAME mastering_embedded
  COMMAND mastering_embedded_test
    "${CMAKE_BINARY_DIR}/clap/MasteringSuite.clap"
    "${CMAKE_SOURCE_DIR}/assets/fonts/Jost-ExtraBold.ttf")
endif()  # SUITE_X11

add_executable(mastering_dsp_test test/test_mastering.cpp)
target_link_libraries(mastering_dsp_test PRIVATE mastering_ebur128)
target_compile_features(mastering_dsp_test PRIVATE cxx_std_17)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(mastering_dsp_test PRIVATE -Wall -Wextra)
endif()
add_test(NAME mastering_dsp COMMAND mastering_dsp_test)

add_executable(mastering_preset_test test/test_presets.cpp)
target_link_libraries(mastering_preset_test PRIVATE mastering_ui)
target_compile_features(mastering_preset_test PRIVATE cxx_std_17)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(mastering_preset_test PRIVATE -Wall -Wextra)
endif()
add_test(NAME mastering_presets COMMAND mastering_preset_test)

if(NOT APPLE AND LILV_FOUND)
  add_executable(mastering_lv2_host_test test/lv2_host_test.cpp)
  target_include_directories(mastering_lv2_host_test PRIVATE
    "${CMAKE_SOURCE_DIR}/src" ${PKG_CONFIG_LV2_INCLUDE_DIRS})
  target_link_libraries(mastering_lv2_host_test PRIVATE PkgConfig::LILV)
  target_compile_features(mastering_lv2_host_test PRIVATE cxx_std_17)
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(mastering_lv2_host_test PRIVATE -Wall -Wextra)
  endif()
  add_dependencies(mastering_lv2_host_test mastering_lv2_bundle)
  add_test(NAME mastering_lv2_host
    COMMAND mastering_lv2_host_test "${LV2_BUNDLE_DIR}")
endif()

if(SUITE_X11)
add_executable(mastering_lv2_ui_host_test test/lv2_ui_host_test.cpp)
target_include_directories(mastering_lv2_ui_host_test PRIVATE
  "${CMAKE_SOURCE_DIR}/src" ${PKG_CONFIG_LV2_INCLUDE_DIRS})
target_link_libraries(mastering_lv2_ui_host_test PRIVATE PkgConfig::X11
  ${CMAKE_DL_LIBS})
target_compile_features(mastering_lv2_ui_host_test PRIVATE cxx_std_17)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(mastering_lv2_ui_host_test PRIVATE -Wall -Wextra)
endif()
add_dependencies(mastering_lv2_ui_host_test mastering_lv2_bundle)
if(XVFB_RUN)
  add_test(NAME mastering_lv2_ui_host
    COMMAND "${XVFB_RUN}" -a -s "-screen 0 1600x1000x24"
      "$<TARGET_FILE:mastering_lv2_ui_host_test>" "${LV2_BUNDLE_DIR}")
else()
  add_test(NAME mastering_lv2_ui_host
    COMMAND mastering_lv2_ui_host_test "${LV2_BUNDLE_DIR}")
endif()
endif()  # SUITE_X11
