cmake_minimum_required(VERSION 3.25)
project(TerrorsOfTheVoid VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(COMMONLIB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/extern/CommonLibSSE-NG" CACHE PATH "alandtse's CommonLibSSE-NG")
if(NOT EXISTS "${COMMONLIB_DIR}/CMakeLists.txt")
	message(FATAL_ERROR "CommonLibSSE-NG is missing: clone https://github.com/alandtse/CommonLibSSE-NG (19.0.0, with submodules) into extern/CommonLibSSE-NG")
endif()
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory("${COMMONLIB_DIR}" CommonLibSSE EXCLUDE_FROM_ALL)
if(NOT COMMAND add_commonlibsse_plugin)
	include("${COMMONLIB_DIR}/cmake/CommonLibSSE.cmake")
endif()

find_package(nlohmann_json CONFIG REQUIRED)

add_commonlibsse_plugin(${PROJECT_NAME} NAME "Terrors of the Void" AUTHOR "Saint" VERSION ${PROJECT_VERSION} USE_ADDRESS_LIBRARY SOURCES
	src/main.cpp
	src/Attacks.cpp
	src/Creatures.cpp
	src/Drawing.cpp
	src/Forms.cpp
	src/Gameplay.cpp
	src/Items.cpp
	src/Localization.cpp
	src/Menu.cpp
	src/Settings.cpp
	src/Shapes.cpp
	src/Sounds.cpp
	src/Sunlight.cpp
	src/Visuals.cpp
)
target_compile_features(${PROJECT_NAME} PRIVATE cxx_std_23)
target_compile_definitions(${PROJECT_NAME} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING)
target_compile_options(${PROJECT_NAME} PRIVATE /Zc:preprocessor /permissive- /EHsc /utf-8 /W4 /external:W0 /external:anglebrackets /Zi)
target_link_options(${PROJECT_NAME} PRIVATE /DEBUG:FULL /OPT:REF /OPT:ICF)
target_include_directories(${PROJECT_NAME} PRIVATE src)
target_include_directories(${PROJECT_NAME} SYSTEM PRIVATE extern/SKSEMenuFramework extern/DarkLight)
target_precompile_headers(${PROJECT_NAME} PRIVATE src/PCH.h)
target_link_libraries(${PROJECT_NAME} PRIVATE nlohmann_json::nlohmann_json)

option(TERRORS_TESTS "Build the offline tests" ON)
if(TERRORS_TESTS)
	enable_testing()
	add_executable(TerrorsTests tests/Tests.cpp src/Drawing.cpp src/Shapes.cpp src/Visuals.cpp)
	target_compile_features(TerrorsTests PRIVATE cxx_std_23)
	target_compile_definitions(TerrorsTests PRIVATE NOMINMAX)
	target_compile_options(TerrorsTests PRIVATE /Zc:preprocessor /permissive- /EHsc /utf-8 /W4)
	target_include_directories(TerrorsTests PRIVATE src extern/DarkLight)
	add_test(NAME TerrorsTests COMMAND TerrorsTests)
endif()
