# SPDX-FileCopyrightText: Team OpenVPI
# SPDX-License-Identifier: LGPL-3.0-or-later

find_package(Qt6 REQUIRED COMPONENTS Test)
add_executable(tst_dspxproject_DocumentBatch tst_DocumentBatch.cpp)
target_link_libraries(tst_dspxproject_DocumentBatch PRIVATE dspxproject Qt6::Test)
set_target_properties(tst_dspxproject_DocumentBatch PROPERTIES AUTOMOC ON CXX_STANDARD 20 CXX_STANDARD_REQUIRED TRUE)
add_test(NAME tst_dspxproject_DocumentBatch COMMAND tst_dspxproject_DocumentBatch)
if(WIN32)
    string(REPLACE ";" "\\;" test_path "$<TARGET_FILE_DIR:dspxproject>;$<TARGET_FILE_DIR:Qt6::Core>;$ENV{PATH}")
    set_tests_properties(tst_dspxproject_DocumentBatch PROPERTIES ENVIRONMENT "PATH=${test_path}")
endif()
