cmake_minimum_required(VERSION 3.21)
project(PrawnstarBlockchain VERSION 0.1.0 LANGUAGES CXX)

# The initial foundation sprint supports Linux and macOS. No public network.
if(NOT UNIX)
    message(FATAL_ERROR "Foundation development builds currently support Unix-like systems only.")
endif()
option(PRAWNSTAR_BUILD_NODE "Build the loopback-only prototype node (requires Boost)" ON)
option(PRAWNSTAR_ENABLE_SANITIZERS "Enable ASan and UBSan on supported compilers" OFF)
include(CTest)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
find_package(OpenSSL 3.0 REQUIRED COMPONENTS Crypto)
find_package(Threads REQUIRED)

add_library(PrawnstarBlockchainLib
    AccountModel.cpp Block.cpp Blockchain.cpp Crypto.cpp Message.cpp Node.cpp
    P2PServer.cpp ProofOfStake.cpp SocketCommunication.cpp SocketConnector.cpp
    Transaction.cpp TransactionPool.cpp Wallet.cpp utils.cpp)
target_include_directories(PrawnstarBlockchainLib PUBLIC "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(PrawnstarBlockchainLib PUBLIC OpenSSL::Crypto Threads::Threads)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(PrawnstarBlockchainLib PRIVATE -Wall -Wextra -Wpedantic)
endif()
if(PRAWNSTAR_ENABLE_SANITIZERS AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(PrawnstarBlockchainLib PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(PrawnstarBlockchainLib PUBLIC -fsanitize=address,undefined)
endif()

if(PRAWNSTAR_BUILD_NODE)
    find_package(Boost 1.74 REQUIRED COMPONENTS system)
    add_executable(Prawnstar main.cpp NodeService.cpp NodeApi.cpp)
    target_link_libraries(Prawnstar PRIVATE PrawnstarBlockchainLib Boost::system)
endif()

if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_executable(PrawnstarFoundationTests tests/FoundationTests.cpp)
    target_link_libraries(PrawnstarFoundationTests PRIVATE PrawnstarBlockchainLib)
    add_test(NAME foundation COMMAND "${Python3_EXECUTABLE}"
        "${PROJECT_SOURCE_DIR}/tests/run_foundation.py"
        "$<TARGET_FILE:PrawnstarFoundationTests>")
    if(PRAWNSTAR_BUILD_NODE)
        add_test(NAME loopback_api COMMAND "${Python3_EXECUTABLE}"
            "${PROJECT_SOURCE_DIR}/tests/smoke_node.py" "$<TARGET_FILE:Prawnstar>")
        set_tests_properties(loopback_api PROPERTIES TIMEOUT 30)
    endif()
endif()
# Legacy classroom examples and obsolete GoogleTest fixtures are deliberately
# outside the foundation build until their assumptions are migrated.
