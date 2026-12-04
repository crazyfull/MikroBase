add_executable(StaticLinkTest StaticLinkTest.cpp)
target_link_libraries(StaticLinkTest PRIVATE MikroBaseCore)
if(MIKROBASE_STATIC)
    target_link_options(StaticLinkTest PRIVATE -static -static-libgcc -static-libstdc++)
endif()
add_test(NAME StaticLinkTest COMMAND StaticLinkTest)

# The release binary must really be static: ldd has to refuse it
add_test(NAME ExecutableIsStatic
    COMMAND sh -c "! ldd $<TARGET_FILE:MikroBase> >/dev/null 2>&1")

add_executable(DatabaseTest DatabaseTest.cpp)
target_link_libraries(DatabaseTest PRIVATE MikroBaseCore)
if(MIKROBASE_STATIC)
    target_link_options(DatabaseTest PRIVATE -static -static-libgcc -static-libstdc++)
endif()
add_test(NAME DatabaseTest COMMAND DatabaseTest)

add_executable(RepositoryTest RepositoryTest.cpp)
target_link_libraries(RepositoryTest PRIVATE MikroBaseCore)
if(MIKROBASE_STATIC)
    target_link_options(RepositoryTest PRIVATE -static -static-libgcc -static-libstdc++)
endif()
add_test(NAME RepositoryTest COMMAND RepositoryTest)

add_executable(RadiusTest RadiusTest.cpp)
target_link_libraries(RadiusTest PRIVATE MikroBaseCore)
if(MIKROBASE_STATIC)
    target_link_options(RadiusTest PRIVATE -static -static-libgcc -static-libstdc++)
endif()
add_test(NAME RadiusTest COMMAND RadiusTest)

add_executable(WebApiTest WebApiTest.cpp)
target_link_libraries(WebApiTest PRIVATE MikroBaseCore)
target_compile_definitions(WebApiTest PRIVATE MIKROBASE_UI_DIR="${CMAKE_SOURCE_DIR}/ui")
if(MIKROBASE_STATIC)
    target_link_options(WebApiTest PRIVATE -static -static-libgcc -static-libstdc++)
endif()
add_test(NAME WebApiTest COMMAND WebApiTest)
