cmake_minimum_required(VERSION 3.16)
project(WebGraphApp)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)

set(CMAKE_PREFIX_PATH "${CMAKE_PREFIX_PATH};/usr/lib/x86_64-linux-gnu/cmake/Qt6")

find_package(Qt6 REQUIRED COMPONENTS Core Widgets Sql Network Charts)
find_package(PostgreSQL REQUIRED)

message(STATUS "PostgreSQL found: ${PostgreSQL_FOUND}")
message(STATUS "PostgreSQL include dirs: ${PostgreSQL_INCLUDE_DIRS}")
message(STATUS "PostgreSQL library dirs: ${PostgreSQL_LIBRARY_DIRS}")
message(STATUS "PostgreSQL libraries: ${PostgreSQL_LIBRARIES}")

# Добавляем ресурсы
qt_add_resources(WebGraphApp_RESOURCES "resources.qrc")

add_executable(WebGraphApp
    main.cpp
    WebGraphApp.cpp
    WebGraphApp.h
    WebGraphApp.ui
    WebServer.cpp
    WebServer.h
    MathParser.h
    MathParser.cpp
    ${WebGraphApp_RESOURCES}  # Добавляем ресурсы
)

target_link_libraries(WebGraphApp PRIVATE
    Qt6::Core
    Qt6::Widgets
    Qt6::Sql
    Qt6::Network
    Qt6::Charts
    ${PostgreSQL_LIBRARIES}
)

target_include_directories(WebGraphApp PRIVATE ${PostgreSQL_INCLUDE_DIRS})
target_link_directories(WebGraphApp PRIVATE ${PostgreSQL_LIBRARY_DIRS})
