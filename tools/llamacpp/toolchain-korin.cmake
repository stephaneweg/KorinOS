# Chaine d'outils de CMake pour llama.cpp construit dans Korin PC (tools/llamacpp/build.sh).
#  * uname -m repond « armpi ? » : sans CMAKE_SYSTEM_PROCESSOR, ggml se croit sur ARM et compile ses noyaux ARM ;
#    nommer le systeme (ARMPI, Modules/Platform/ARMPI.cmake du CMake de Korin) suffit a ce que le processeur donne ici
#    soit pris ;
#  * newlib ne declare wcwidth (common/console.cpp), strcasestr... qu'avec une macro de fonctions : _GNU_SOURCE.
set(CMAKE_SYSTEM_NAME ARMPI)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_C_COMPILER /devtools/gcc/bin/gcc)
set(CMAKE_CXX_COMPILER /devtools/gcc/bin/g++)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
#  * le malloc de newlib refuse les blocs de 2 Go et plus : ggml les prend par mmap des 1 Go (patch 0001).
set(CMAKE_C_FLAGS_INIT "-D_GNU_SOURCE -DGGML_KORIN_BIGALLOC=0x40000000UL")
set(CMAKE_CXX_FLAGS_INIT "-D_GNU_SOURCE -DGGML_KORIN_BIGALLOC=0x40000000UL")
