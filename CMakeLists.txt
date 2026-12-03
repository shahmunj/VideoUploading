cmake_minimum_required(VERSION 3.10)
project(VideoUploading)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include_directories(Database/include)

add_executable(main
    Database/src/main.cpp
    Database/src/video_serializer.cpp
    Database/src/pager.cpp
)

add_executable(serializer_tests
    Database/tests/test_serializer.cpp
    Database/src/video_serializer.cpp
)

add_executable(pager_tests
    Database/tests/test_pager.cpp
    Database/src/pager.cpp
)

add_executable(node_tests
    Database/tests/test_node.cpp
    Database/src/btree/node.cpp
    Database/src/btree/internal_node.cpp
    Database/src/btree/leaf_node.cpp
    Database/src/btree/meta_page.cpp
)
add_executable(integration_test
    Database/tests/test_integration.cpp
    Database/src/pager.cpp
    Database/src/btree/node.cpp
    Database/src/btree/internal_node.cpp
    Database/src/btree/leaf_node.cpp
)

add_executable(btree_integration_test
    Database/tests/test_btree_integration.cpp
    Database/src/pager.cpp
    Database/src/video_serializer.cpp
    Database/src/btree/node.cpp
    Database/src/btree/internal_node.cpp
    Database/src/btree/leaf_node.cpp
    Database/src/btree/meta_page.cpp
    Database/src/btree/btree.cpp
)

add_executable(btree_stress_test
    Database/tests/test_btree_stress.cpp
    Database/src/pager.cpp
    Database/src/video_serializer.cpp
    Database/src/btree/node.cpp
    Database/src/btree/internal_node.cpp
    Database/src/btree/leaf_node.cpp
    Database/src/btree/meta_page.cpp
    Database/src/btree/btree.cpp)
target_compile_definitions(btree_stress_test PRIVATE SMALL_INTERNAL_NODES)
add_executable(internal_node_tests
    Database/tests/test_internal_node.cpp
    Database/src/btree/node.cpp
    Database/src/btree/internal_node.cpp)

add_executable(leaf_delete_tests
    Database/tests/test_leaf_delete.cpp
    Database/src/btree/node.cpp
    Database/src/btree/leaf_node.cpp)

add_executable(btree_delete_test
    Database/tests/test_btree_delete.cpp
    Database/src/pager.cpp
    Database/src/video_serializer.cpp
    Database/src/btree/node.cpp
    Database/src/btree/internal_node.cpp
    Database/src/btree/leaf_node.cpp
    Database/src/btree/meta_page.cpp
    Database/src/btree/btree.cpp)
target_compile_definitions(btree_delete_test PRIVATE SMALL_INTERNAL_NODES)
