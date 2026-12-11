add_library(orca-object STATIC
    object/object.cpp
)

target_include_directories(orca-object PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_library(orca-math STATIC
    math/vector2.cpp
    math/vector3.cpp
    math/vector4.cpp
    math/basis.cpp
    math/transform_2d.cpp
    math/transform_3d.cpp
    math/projection.cpp
    math/aabb.cpp
)

target_include_directories(orca-math PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_library(orca-core STATIC
    os/time.cpp
    io/file_access.cpp
    io/dir_access.cpp
    io/path.cpp
    io/logging.cpp
)

target_include_directories(orca-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_library(orca-input STATIC 
    input/input.cpp
)
target_link_libraries(orca-input PRIVATE orca-math orca-core)
target_include_directories(orca-input PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/input")