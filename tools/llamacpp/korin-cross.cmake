# Chaine CMake de llama.cpp construit en croise dans WSL pour Korin PC (tools/llamacpp/build-cross.sh), reprise de
# tools/blender/korin.cmake. Variables d'environnement : KORIN_POSIX (build/pc/posix), KORIN_TOOLCHAINS (defaut
# /opt/toolchains), KORIN_LLAMA_DEPS (en-tetes de Vulkan et de SPIR-V).
#  * CMake voit un « Linux » (UNIX), mais __linux__ n'est pas defini : ggml prend ses chemins POSIX generiques ;
#  * newlib ne declare wcwidth, strcasestr... qu'avec une macro de fonctions : _GNU_SOURCE ;
#  * le malloc de newlib refuse les blocs de 2 Go et plus : ggml les prend par mmap des 1 Go (0001-ggml-gros-blocs-par-mmap.patch).
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(KORIN ON)
if(DEFINED ENV{KORIN_TOOLCHAINS})
	set(_tc "$ENV{KORIN_TOOLCHAINS}/x86_64-onyx-elf-14.2/bin/x86_64-onyx-elf-")
else()
	set(_tc "/opt/toolchains/x86_64-onyx-elf-14.2/bin/x86_64-onyx-elf-")
endif()
set(KORIN_POSIX "$ENV{KORIN_POSIX}")
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES KORIN_POSIX)

set(CMAKE_C_COMPILER ${_tc}gcc)
set(CMAKE_CXX_COMPILER ${_tc}g++)
set(CMAKE_AR ${_tc}ar CACHE FILEPATH "")
set(CMAKE_RANLIB ${_tc}ranlib CACHE FILEPATH "")
set(CMAKE_STRIP ${_tc}strip CACHE FILEPATH "")
set(_flags "-specs=${KORIN_POSIX}/lib/posix.specs -D_GNU_SOURCE -DFD_SETSIZE=1024 -DGGML_KORIN_BIGALLOC=0x40000000UL -ffunction-sections -fdata-sections -g0")
set(CMAKE_C_FLAGS_INIT "${_flags}")
set(CMAKE_CXX_FLAGS_INIT "${_flags}")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-Wl,--gc-sections")
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "")

set(CMAKE_FIND_ROOT_PATH "${KORIN_POSIX}")
if(DEFINED ENV{KORIN_LLAMA_DEPS})
	list(APPEND CMAKE_FIND_ROOT_PATH "$ENV{KORIN_LLAMA_DEPS}")
endif()
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
