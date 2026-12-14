# libjxl (solo el decodificador, estático) compilado desde sus fuentes, con las versiones de
# highway, brotli y skcms que fija libjxl 0.13.0 en deps.sh. Se bajan al configurar con SHA-256
# fijo; no hacen falta submódulos ni paquetes del sistema, y es lo mismo en Windows, macOS
# (universal) y Linux.
#
# Resultado: el target JXL::dec, con jxl/decode.h y jxl/cms.h (gestor de color skcms incluido).

include_guard(GLOBAL)
include(FetchContent)

set(JXL_VERSION 0.13.0)

# Las tres dependencias se extraen dentro de libjxl/third_party, donde las busca su CMake.
FetchContent_Declare(
  libjxl
  URL "https://github.com/libjxl/libjxl/archive/refs/tags/v${JXL_VERSION}.tar.gz"
  URL_HASH SHA256=24d18c9af2d1f5a17730b3f8d3f70a5c16e5ac303f5d9d5fe9dc00cf7ca82af2
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  SOURCE_SUBDIR
  _solo_descargar
)
FetchContent_MakeAvailable(libjxl)

function(_jxl_third_party name url sha)
  set(_dir "${libjxl_SOURCE_DIR}/third_party/${name}")
  FetchContent_Declare(
    jxl_${name}
    URL "${url}"
    URL_HASH SHA256=${sha}
    SOURCE_DIR
    "${_dir}"
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR
    _solo_descargar
  )
  FetchContent_MakeAvailable(jxl_${name})
endfunction()

_jxl_third_party(
  highway
  "https://github.com/google/highway/archive/457c891775a7397bdb0376bb1031e6e027af1c48.tar.gz"
  5124b0501c98d9930dbb065bfa1a5bbbd59ce0f12facb7e1e33aaef01a5f1f1a
)
_jxl_third_party(
  brotli
  "https://github.com/google/brotli/archive/db24a98aed38a16de78cc05ca15cdd8dc2a0d92d.tar.gz"
  113b9685dfc14dd2f3360d077283266eec2fbdfb0fe3e5600f11be151da0d68e
)
_jxl_third_party(
  skcms
  "https://github.com/google/skcms/archive/96d9171c94b937a1b5f0293de7309ac16311b722.tar.gz"
  9bb4b5bba0b7c04f6c2bce9ff713d61e23c9a20c4945161ae16290498ad74627
)

function(_jxl_add)
  # Solo la biblioteca: sin herramientas, pruebas, codificadores de PNG/JPEG/EXR ni docs.
  set(BUILD_TESTING OFF)
  set(BUILD_SHARED_LIBS OFF)
  set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
  set(JPEGXL_STATIC OFF)
  set(JPEGXL_ENABLE_TOOLS OFF)
  set(JPEGXL_ENABLE_DOXYGEN OFF)
  set(JPEGXL_ENABLE_MANPAGES OFF)
  set(JPEGXL_ENABLE_BENCHMARK OFF)
  set(JPEGXL_ENABLE_EXAMPLES OFF)
  set(JPEGXL_ENABLE_JNI OFF)
  set(JPEGXL_ENABLE_SJPEG OFF)
  set(JPEGXL_ENABLE_OPENEXR OFF)
  set(JPEGXL_ENABLE_SKCMS ON)
  set(JPEGXL_ENABLE_VIEWERS OFF)
  set(JPEGXL_ENABLE_PLUGINS OFF)
  set(JPEGXL_ENABLE_TCMALLOC OFF)
  set(JPEGXL_ENABLE_FUZZERS OFF)
  set(JPEGXL_ENABLE_DEVTOOLS OFF)
  set(JPEGXL_ENABLE_TRANSCODE_JPEG OFF)
  set(JPEGXL_BUNDLE_LIBPNG OFF)
  set(JPEGXL_FORCE_SYSTEM_BROTLI OFF)
  set(JPEGXL_FORCE_SYSTEM_HWY OFF)
  set(JPEGXL_FORCE_SYSTEM_LCMS2 OFF)
  set(JPEGXL_WARNINGS_AS_ERRORS OFF)
  set(CMAKE_COMPILE_WARNING_AS_ERROR OFF)
  set(CMAKE_POSITION_INDEPENDENT_CODE ON)
  set(CMAKE_FOLDER deps/libjxl)
  # brotli usa el prefijo en un REGEX REPLACE: con '\' de Windows ("C:\ProgramData...") falla
  file(TO_CMAKE_PATH "${CMAKE_INSTALL_PREFIX}" CMAKE_INSTALL_PREFIX)

  # Las banderas de advertencia de la plantilla de OBS son para el código del plugin, no para
  # libjxl: el subdirectorio hereda las opciones del directorio al crearse, así que se vacían
  # mientras se agrega y se restauran después.
  get_directory_property(_saved_options COMPILE_OPTIONS)
  set_directory_properties(PROPERTIES COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:MSVC>:/MP>")
  add_subdirectory("${libjxl_SOURCE_DIR}" "${libjxl_BINARY_DIR}" EXCLUDE_FROM_ALL SYSTEM)
  set_directory_properties(PROPERTIES COMPILE_OPTIONS "${_saved_options}")
endfunction()
_jxl_add()

# En Xcode, la plantilla pone las advertencias como atributos del proyecto
# (CMAKE_XCODE_ATTRIBUTE_*, incluido GCC_TREAT_WARNINGS_AS_ERRORS), que no dependen de las
# opciones del directorio: libjxl fallaba con -Werror,-Wshorten-64-to-32. Se apagan en cada
# target de libjxl, highway y brotli.
function(_jxl_collect_targets dir out)
  get_directory_property(_t DIRECTORY "${dir}" BUILDSYSTEM_TARGETS)
  get_directory_property(_subs DIRECTORY "${dir}" SUBDIRECTORIES)
  foreach(_s IN LISTS _subs)
    _jxl_collect_targets("${_s}" _more)
    list(APPEND _t ${_more})
  endforeach()
  set(${out} ${_t} PARENT_SCOPE)
endfunction()

_jxl_collect_targets("${libjxl_SOURCE_DIR}" _jxl_targets)
foreach(_tgt IN LISTS _jxl_targets)
  get_target_property(_type ${_tgt} TYPE)
  if(_type STREQUAL "INTERFACE_LIBRARY" OR _type STREQUAL "UTILITY")
    continue()
  endif()
  set_target_properties(
    ${_tgt}
    PROPERTIES
      COMPILE_WARNING_AS_ERROR OFF
      XCODE_ATTRIBUTE_GCC_TREAT_WARNINGS_AS_ERRORS NO
      XCODE_ATTRIBUTE_GCC_WARN_64_TO_32_BIT_CONVERSION NO
      XCODE_ATTRIBUTE_CLANG_WARN_COMMA NO
      XCODE_ATTRIBUTE_GCC_WARN_SIGN_COMPARE NO
      XCODE_ATTRIBUTE_GCC_WARN_UNUSED_PARAMETER NO
      XCODE_ATTRIBUTE_WARNING_CFLAGS ""
  )
endforeach()

# JXL::dec: el decodificador de libjxl (estático) con el gestor de color (jxl_cms), el ejecutor
# en paralelo (jxl_threads) y las dependencias internas (highway, brotli para las cajas).
#
# No se usa jxl_dec-internal de libjxl: es una biblioteca hecha solo de objetos de otro target
# ($<TARGET_OBJECTS:jxl_dec-obj>), y Xcode no genera esas bibliotecas ("ld: library
# 'jxl_dec-internal' not found"). Esta es la misma, con un archivo fuente propio.
find_package(Threads REQUIRED)
set(_jxl_stub "${CMAKE_CURRENT_BINARY_DIR}/jxl_plugin_dec_stub.c")
file(WRITE "${_jxl_stub}" "/* Xcode necesita al menos una fuente propia en la biblioteca */\nint sjxl_dec_stub;\n")
add_library(jxl_plugin_dec STATIC "${_jxl_stub}" $<TARGET_OBJECTS:jxl_dec-obj>)
target_link_libraries(
  jxl_plugin_dec
  PUBLIC jxl_base jxl_cms jxl_threads hwy brotlidec brotlicommon Threads::Threads
)
target_compile_definitions(jxl_plugin_dec PUBLIC JXL_STATIC_DEFINE JXL_CMS_STATIC_DEFINE JXL_THREADS_STATIC_DEFINE)
set_target_properties(
  jxl_plugin_dec
  PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    FOLDER deps/libjxl
    COMPILE_WARNING_AS_ERROR OFF
    XCODE_ATTRIBUTE_GCC_TREAT_WARNINGS_AS_ERRORS NO
)
add_library(JXL::dec ALIAS jxl_plugin_dec)
