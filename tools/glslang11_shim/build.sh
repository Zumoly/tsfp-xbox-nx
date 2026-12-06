#!/usr/bin/env bash
# Make an offline glslang for the Switch Vulkan NRO from glslang 11 source (the
# BO2 build kit's copy) when github is unreachable: v11 has the whole C API the
# nv2a_vk renderer calls, but no glslang-config.cmake and no
# glslang-default-resource-limits library. This builds that library from v11's
# StandAlone sources and writes a config with the target names glslang 15 has.
#   SRC=glslang source, BUILD=its cmake build dir, PREFIX=install (GLSLANG_DIR)
set -euo pipefail
: "${SRC:=/out/glslang-src}" "${BUILD:=/out/glslang-build}" "${PREFIX:=/out/glslang-switch}"
TC=/opt/devkitpro/cmake/Switch.cmake
mkdir -p "$PREFIX/include/glslang/Public" /tmp/rl
sed 's#"../glslang/Include/glslang_c_interface.h"#<glslang/Include/glslang_c_interface.h>#' \
    "$SRC/StandAlone/resource_limits_c.h" > "$PREFIX/include/glslang/Public/resource_limits_c.h"
cat > /tmp/rl/CMakeLists.txt <<EOT
cmake_minimum_required(VERSION 3.13)
project(rl CXX)
add_library(glslang-default-resource-limits STATIC $SRC/StandAlone/ResourceLimits.cpp $SRC/StandAlone/resource_limits_c.cpp)
target_include_directories(glslang-default-resource-limits PRIVATE $SRC $SRC/StandAlone $PREFIX/include)
# v11 builds no OS layer for a Generic target: its pthread one works on libnx
add_library(OSDependent STATIC $SRC/glslang/OSDependent/Unix/ossource.cpp)
target_include_directories(OSDependent PRIVATE $SRC)
EOT
cmake -S /tmp/rl -B /tmp/rl/b -G Ninja -DCMAKE_TOOLCHAIN_FILE=$TC -DCMAKE_BUILD_TYPE=Release >/dev/null
ninja -C /tmp/rl/b >/dev/null
cp /tmp/rl/b/libglslang-default-resource-limits.a /tmp/rl/b/libOSDependent.a "$PREFIX/lib/"
mkdir -p "$PREFIX/lib/cmake/glslang"
cat > "$PREFIX/lib/cmake/glslang/glslang-config.cmake" <<'EOT'
# glslang 11 dressed as glslang 15's package (tools/glslang11_shim/build.sh)
get_filename_component(_G "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
if(NOT TARGET glslang::glslang)
  add_library(glslang::glslang INTERFACE IMPORTED)
  set_target_properties(glslang::glslang PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${_G}/include"
    INTERFACE_LINK_LIBRARIES "-Wl,--start-group;${_G}/lib/libSPIRV.a;${_G}/lib/libglslang.a;${_G}/lib/libMachineIndependent.a;${_G}/lib/libGenericCodeGen.a;${_G}/lib/libOGLCompiler.a;${_G}/lib/libOSDependent.a;-Wl,--end-group;stdc++;pthread")
  add_library(glslang::SPIRV INTERFACE IMPORTED)
  set_target_properties(glslang::SPIRV PROPERTIES INTERFACE_LINK_LIBRARIES glslang::glslang)
  add_library(glslang::glslang-default-resource-limits INTERFACE IMPORTED)
  set_target_properties(glslang::glslang-default-resource-limits PROPERTIES
    INTERFACE_LINK_LIBRARIES "${_G}/lib/libglslang-default-resource-limits.a;glslang::glslang")
endif()
EOT
echo "glslang 11 shim installed in $PREFIX"
