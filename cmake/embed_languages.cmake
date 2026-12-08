# SPDX-License-Identifier: GPL-3.0-or-later
# tome_embed_languages(<output.cpp> <dir>): writes a source file defining
# tome::language::kEmbeddedLanguages with the text of every <dir>/*.json
# (the catalogs of Tome's interface, core/i18n.h). CMake re-runs when a file
# is added, removed or edited.
function(tome_embed_languages output dir)
    file(GLOB files CONFIGURE_DEPENDS "${dir}/*.json")
    list(SORT files)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${files})
    set(entries "")
    foreach(path IN LISTS files)
        get_filename_component(name "${path}" NAME)
        file(READ "${path}" text)
        string(FIND "${text}" ")tome_json\"" clash)
        if(NOT clash EQUAL -1)
            message(FATAL_ERROR "${path} contains the raw-string delimiter )tome_json\"")
        endif()
        string(APPEND entries "    {\"${name}\", R\"tome_json(${text})tome_json\"},\n")
    endforeach()
    list(LENGTH files count)
    if(count EQUAL 0)
        # An array can't be empty: one entry that no catalog parses from.
        set(entries "    {\"\", \"\"},\n")
    endif()
    set(content "// Generated from ${dir} by cmake/embed_languages.cmake. Do not edit.\n")
    string(APPEND content "#include \"core/embedded_languages.h\"\n\nnamespace tome::language {\n\n")
    string(APPEND content "extern const EmbeddedLanguage kEmbeddedLanguages[] = {\n${entries}};\n")
    string(APPEND content "extern const size_t kEmbeddedLanguageCount = ${count};\n\n} // namespace tome::language\n")
    file(WRITE "${output}.tmp" "${content}")
    configure_file("${output}.tmp" "${output}" COPYONLY)
endfunction()
