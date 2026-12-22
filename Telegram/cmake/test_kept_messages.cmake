# This file is part of LuxGram, based on AyuGram Desktop.
#
# It is licensed under the same terms: GNU GPL v. 3 with OpenSSL exception.

if (WIN32 AND NOT DESKTOP_APP_USE_PACKAGED)
    add_executable(test_kept_messages)
    init_non_host_target(test_kept_messages "(tests)")

    target_precompile_headers(test_kept_messages
    PRIVATE
        $<$<COMPILE_LANGUAGE:CXX,OBJCXX>:${src_loc}/tests/test_kept_messages_pch.h>
    )
    nice_target_sources(test_kept_messages ${src_loc}
    PRIVATE
        ayu/data/ayu_database.cpp
        ayu/data/ayu_database.h
        ayu/data/entities.h
        ayu/data/raw_message.cpp
        ayu/data/raw_message.h
        ayu/libs/sqlite/sqlite3.c
        ayu/libs/sqlite/sqlite3.h
        ayu/libs/sqlite/sqlite_orm.h
        tests/test_kept_messages.cpp
        tests/test_kept_messages_pch.h
    )
    target_include_directories(test_kept_messages PRIVATE ${src_loc})
    target_link_libraries(test_kept_messages
    PRIVATE
        tdesktop::td_scheme
        desktop-app::lib_base
        desktop-app::lib_tl
        desktop-app::external_qt
    )
    target_link_options(test_kept_messages PRIVATE /OPT:REF)

    set_target_properties(test_kept_messages PROPERTIES
        EXCLUDE_FROM_ALL TRUE
        EXCLUDE_FROM_DEFAULT_BUILD TRUE
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/test_kept_messages
    )
endif()
