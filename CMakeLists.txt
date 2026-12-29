cmake_minimum_required(VERSION 3.21)

# QPM 2 writes the resolved compiler and linker settings to toolchain.json.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/toolchain.json" QPM)
string(JSON COMPILE_ID GET "${QPM}" packageId)
string(JSON MOD_VERSION GET "${QPM}" packageVersion)
string(JSON EXTERN_DIR GET "${QPM}" externDir)
string(JSON BUILD_OUT GET "${QPM}" buildOut)
if(NOT CMAKE_ANDROID_NDK)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/ndkpath.txt")
        file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/ndkpath.txt" CMAKE_ANDROID_NDK LIMIT_COUNT 1)
    else()
        set(CMAKE_ANDROID_NDK "$ENV{ANDROID_NDK_HOME}")
    endif()
endif()
set(CMAKE_TOOLCHAIN_FILE "${CMAKE_ANDROID_NDK}/build/cmake/android.toolchain.cmake")
set(ANDROID_PLATFORM 26)
set(ANDROID_ABI arm64-v8a)
set(ANDROID_STL c++_static)
set(ANDROID_USE_LEGACY_TOOLCHAIN_FILE OFF)

project(${COMPILE_ID})

# Fetch the exact upstream archive used by the experimental native adapter.
set(PUBLISHER_ARCHIVE "${CMAKE_BINARY_DIR}/VirtualCameraSystem.aar")
set(PUBLISHER_ROOT "${CMAKE_BINARY_DIR}/virtual-camera-sdk")
set(PUBLISHER_LIB "${CMAKE_BINARY_DIR}/libVirtualCameraSystem.so")
if(NOT EXISTS "${PUBLISHER_LIB}")
    file(DOWNLOAD
        "https://raw.githubusercontent.com/oculus-samples/Unity-VirtualCameraPublisher/52528d813f27c68c464572c04bce98a93d4bd2c4/com.meta.xr.virtualcamerapublisher/Plugins/Android/VirtualCameraSystem.aar"
        "${PUBLISHER_ARCHIVE}"
        EXPECTED_HASH SHA256=2da14a80ee5e00c8d13141dd414509dc866cef13ab9660083d963047db942b26
        TLS_VERIFY ON
        SHOW_PROGRESS
    )
    file(ARCHIVE_EXTRACT INPUT "${PUBLISHER_ARCHIVE}" DESTINATION "${PUBLISHER_ROOT}")
    file(COPY_FILE "${PUBLISHER_ROOT}/jni/arm64-v8a/libVirtualCameraSystem.so" "${PUBLISHER_LIB}")
endif()

# C++ standard
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED 20)

# Provide compile commands so they can be used for intellisense
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Set compiler options
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)
add_compile_options(-frtti -fexceptions -fvisibility=hidden -fvisibility-inlines-hidden -O3)

add_compile_definitions(VERSION="${MOD_VERSION}")
add_compile_definitions(MOD_ID="${COMPILE_ID}")

# Add any extra definitions from the build script
get_cmake_property(variable_names VARIABLES)

foreach(variable_name ${variable_names})
    if(variable_name MATCHES "^_bs_build_def_.*$")
        string(SUBSTRING ${variable_name} 14 -1 definition_name)
        add_compile_definitions(${definition_name}=${${variable_name}})
        message("Added definition: " ${definition_name} "=" ${${variable_name}})
    endif()
endforeach()

# Trim source folder in logcat messages
string(LENGTH "${CMAKE_CURRENT_SOURCE_DIR}/" FOLDER_LENGTH)
add_compile_definitions("PAPER_ROOT_FOLDER_LENGTH=${FOLDER_LENGTH}")

# Define the code directories
set(SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src)
set(INCLUDE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/include)

file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${SOURCE_DIR}/*.cpp" "${SOURCE_DIR}/*.c")
add_library(${COMPILE_ID} SHARED ${sources})

# Add include directories to compilation
function(qpm_list out)
    string(JSON count LENGTH "${QPM}" ${ARGN})
    set(items "")
    if(count GREATER 0)
        math(EXPR last "${count}-1")
        foreach(i RANGE ${last})
            string(JSON item GET "${QPM}" ${ARGN} ${i})
            list(APPEND items "${item}")
        endforeach()
    endif()
    set(${out} "${items}" PARENT_SCOPE)
endfunction()
qpm_list(paths compileOptions includePaths)
qpm_list(system_paths compileOptions systemIncludes)
qpm_list(flags compileOptions cppFlags)
target_include_directories(${COMPILE_ID} PRIVATE ${INCLUDE_DIR} ${EXTERN_DIR}/includes ${paths})
target_include_directories(${COMPILE_ID} SYSTEM PRIVATE ${system_paths})
target_compile_options(${COMPILE_ID} PRIVATE ${flags})

# Link necessary Android libraries
target_link_libraries(${COMPILE_ID} PRIVATE -llog -lEGL -lGLESv3)

string(JSON count LENGTH "${QPM}" linkedBinaries)
math(EXPR last "${count}-1")
foreach(i RANGE ${last})
    string(JSON dep MEMBER "${QPM}" linkedBinaries ${i})
    qpm_list(libs linkedBinaries ${dep})
    foreach(lib IN LISTS libs)
        target_link_libraries(${COMPILE_ID} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/${lib}")
    endforeach()
endforeach()

add_custom_command(
    TARGET ${COMPILE_ID}
    POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "debug"
    COMMAND ${CMAKE_COMMAND} -E rename "lib${COMPILE_ID}.so" "debug/lib${COMPILE_ID}.so"
    COMMAND ${CMAKE_STRIP} -d --strip-all "debug/lib${COMPILE_ID}.so" -o "lib${COMPILE_ID}.so"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_SOURCE_DIR}/${BUILD_OUT}"
    COMMAND ${CMAKE_COMMAND} -E copy "lib${COMPILE_ID}.so" "${CMAKE_CURRENT_SOURCE_DIR}/${BUILD_OUT}/"
    COMMENT "Create stripped and debug libraries"
)
