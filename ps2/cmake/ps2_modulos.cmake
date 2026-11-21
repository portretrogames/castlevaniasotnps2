# Módulos (overlays) do PsyZ ligados direto no ELF do PS2.
#
# No PC cada estágio/chefe/familiar/arma é um .so aberto com dlopen; no PSP, um
# PRX. O PS2 não tem carregador de módulos pronto, então cada overlay:
#   1. compila como OBJECT library (mesmo nome do alvo, para o
#      target_include_directories/compile_definitions do add_overlay valerem);
#   2. vira um único .o pelo ps2_ligar_overlay.py: ld -r; objcopy escondendo
#      todos os nomes globais menos psyz_module_start/stop (renomeados para
#      psyz_mod_<nome>_start/stop), porque os 85 overlays repetem nomes de
#      função e de variável; .data/.bss renomeados para .data.mdata_<nome> e
#      .bss.mbss_<nome> (ficam dentro do .data/.bss do ELF, antes do heap); e
#      símbolos __ps2mod_<nome>_{dados,bss}_{ini,fim} nas pontas. As referências
#      ao jogo principal (DRA, PsyZ) ficam indefinidas no .o e o ld liga com o ELF.
# No fim do diretório (cmake_language DEFER) gera a tabela nome -> funções
# (ps2_modulos_tabela.c), usada por ps2_modulos.c no lugar do dlopen.

set(PSYZ_PS2_MOD_DIR "${CMAKE_BINARY_DIR}/ps2_modulos" CACHE INTERNAL "")

function(psyz_ps2_module target)
    set(oneValueArgs HOST)
    set(multiValueArgs SOURCES)
    cmake_parse_arguments(ARG "" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})
    if(NOT ARG_HOST)
        message(FATAL_ERROR "psyz_ps2_module(${target}): HOST é obrigatório no PS2")
    endif()

    add_library(${target} OBJECT ${ARG_SOURCES} ${PSYZ_MODULE_GLUE})
    target_include_directories(${target} PRIVATE ${PSYZ_MODULE_INCLUDE_DIR})
    target_compile_definitions(${target} PRIVATE PSYZ_MODULE_NAME="${target}")

    set(_out "${PSYZ_PS2_MOD_DIR}/${target}.o")
    add_custom_command(
        OUTPUT "${_out}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${PSYZ_PS2_MOD_DIR}"
        COMMAND python3 "${PSYZ_PS2_DIR}/cmake/ps2_ligar_overlay.py"
                "${CMAKE_C_COMPILER}" "${CMAKE_OBJCOPY}" "${target}" "${_out}"
                "$<TARGET_OBJECTS:${target}>"
        DEPENDS ${target} "$<TARGET_OBJECTS:${target}>"
                "${PSYZ_PS2_DIR}/cmake/ps2_ligar_overlay.py"
        COMMAND_EXPAND_LISTS
        VERBATIM
        COMMENT "PS2: ligando o overlay ${target} no ELF")
    set_source_files_properties("${_out}" PROPERTIES
        EXTERNAL_OBJECT TRUE GENERATED TRUE)
    target_sources(${ARG_HOST} PRIVATE "${_out}")
    set_property(TARGET ${ARG_HOST} APPEND PROPERTY PSYZ_PS2_MODULES ${target})
endfunction()

# Chamada por psyz_exports(<host>) no PS2: agenda a tabela para o fim do diretório.
function(psyz_ps2_host target)
    cmake_language(EVAL CODE "
        cmake_language(DEFER DIRECTORY \"${CMAKE_CURRENT_SOURCE_DIR}\"
            CALL _psyz_ps2_tabela \"${target}\")")
endfunction()

function(_psyz_ps2_tabela target)
    get_target_property(_mods ${target} PSYZ_PS2_MODULES)
    if(NOT _mods)
        set(_mods "")
    endif()
    set(_c "// Gerado pelo CMake (ps2_modulos.cmake). Não editar.\n")
    string(APPEND _c "#include \"ps2_modulos.h\"\n\n")
    foreach(_m ${_mods})
        string(APPEND _c "void psyz_mod_${_m}_start(void*);\nvoid psyz_mod_${_m}_stop(void);\n")
        string(APPEND _c "extern char __ps2mod_${_m}_dados_ini[] __attribute__((weak)), __ps2mod_${_m}_dados_fim[] __attribute__((weak));\n")
        string(APPEND _c "extern char __ps2mod_${_m}_bss_ini[] __attribute__((weak)), __ps2mod_${_m}_bss_fim[] __attribute__((weak));\n")
    endforeach()
    string(APPEND _c "\nconst Ps2Modulo g_Ps2Modulos[] = {\n")
    foreach(_m ${_mods})
        string(APPEND _c "    {\"${_m}\", psyz_mod_${_m}_start, psyz_mod_${_m}_stop,\n")
        string(APPEND _c "     __ps2mod_${_m}_dados_ini, __ps2mod_${_m}_dados_fim, __ps2mod_${_m}_bss_ini, __ps2mod_${_m}_bss_fim},\n")
    endforeach()
    string(APPEND _c "};\nconst int g_Ps2ModulosQtd = sizeof(g_Ps2Modulos) / sizeof(g_Ps2Modulos[0]);\n")
    list(LENGTH _mods _n)
    if(_n EQUAL 0)
        set(_c "#include \"ps2_modulos.h\"\nconst Ps2Modulo g_Ps2Modulos[1];\nconst int g_Ps2ModulosQtd = 0;\n")
    endif()
    # grava num rascunho e copia só se mudou: regravar sempre faria religar o
    # ELF inteiro a cada configuração do CMake
    file(WRITE "${PSYZ_PS2_MOD_DIR}/ps2_modulos_tabela.c.novo" "${_c}")
    execute_process(COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${PSYZ_PS2_MOD_DIR}/ps2_modulos_tabela.c.novo"
        "${PSYZ_PS2_MOD_DIR}/ps2_modulos_tabela.c")
    target_sources(${target} PRIVATE "${PSYZ_PS2_MOD_DIR}/ps2_modulos_tabela.c")
    message(STATUS "PS2: ${_n} overlays ligados no ELF")
endfunction()
