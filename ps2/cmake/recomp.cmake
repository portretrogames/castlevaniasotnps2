# Overlays com funções ainda em assembly no sotn-decomp (parte 6 do port):
# no PS2 elas entram recompiladas (ps2/ferramentas/recomp/recomp.py, runtime
# ps2/psyz_ps2/recomp_rt.c). Incluído pelo CMakeLists da decomp (patch) só no
# PS2; o recomp.py roda na configuração e gera, em build/.../recomp/<nome>/, o C
# traduzido, os dados que só o assembly define, a entrada do overlay e a lista
# dos .c dele (todos os do yaml do splat). O .s vem do splat
# (ferramentas/ps2_compilar.sh extrai do disco antes).
#
# ps2_recomp(<nome> <pasta em src/> <yaml do splat> <variável de saída>)
enable_language(ASM)
set(PS2_RECOMP_DIR "${CMAKE_BINARY_DIR}/recomp")
function(ps2_recomp nome pasta yaml var)
    set(_saida "${PS2_RECOMP_DIR}/${nome}")
    set(_py "${PSYZ_PS2_DIR}/ferramentas/recomp/recomp.py")
    execute_process(
        COMMAND python3 "${_py}" "${CMAKE_SOURCE_DIR}" "${pasta}"
                "${CMAKE_SOURCE_DIR}/config/${yaml}" "${_saida}" "${CMAKE_C_COMPILER}"
        RESULT_VARIABLE _r OUTPUT_VARIABLE _o ERROR_VARIABLE _e)
    if(_r)
        message(FATAL_ERROR "recomp de ${nome}: ${_e}${_o}")
    endif()
    string(STRIP "${_o}" _o)
    message(STATUS "recomp: ${_o}")
    file(STRINGS "${_saida}/fontes.txt" _fontes)
    set(${var}
        "${_saida}/entrada_${nome}.c" ${_fontes}
        "${_saida}/rc_${nome}.c" "${_saida}/dados_${nome}.s" PARENT_SCOPE)
    # o recomp.py lista tudo o que leu (yaml, símbolos, .c, .s): se um deles
    # mudar, o CMake reconfigura e o recomp.py roda de novo
    file(STRINGS "${_saida}/deps.txt" _deps)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_py}" ${_deps})
endfunction()
