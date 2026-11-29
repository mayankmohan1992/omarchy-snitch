cmake_minimum_required(VERSION 3.21)
project(snitch LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Test)
find_package(gRPC CONFIG REQUIRED)
find_package(Protobuf CONFIG REQUIRED)

# The wire protocol OpenSnitch's daemon speaks. It is vendored from
# evilsocket/opensnitch v1.7.2 (GPL-3.0-or-later) and generated at build time,
# never committed. The daemon is the client; this app is the server.
set(PROTO_FILE ${CMAKE_CURRENT_SOURCE_DIR}/proto/ui.proto)
set(PROTO_GEN ${CMAKE_CURRENT_BINARY_DIR}/generated)
file(MAKE_DIRECTORY ${PROTO_GEN})
add_custom_command(
  OUTPUT ${PROTO_GEN}/ui.pb.cc ${PROTO_GEN}/ui.pb.h ${PROTO_GEN}/ui.grpc.pb.cc ${PROTO_GEN}/ui.grpc.pb.h
  COMMAND $<TARGET_FILE:protobuf::protoc>
          --proto_path=${CMAKE_CURRENT_SOURCE_DIR}/proto
          --cpp_out=${PROTO_GEN}
          --grpc_out=${PROTO_GEN}
          --plugin=protoc-gen-grpc=$<TARGET_FILE:gRPC::grpc_cpp_plugin>
          ${PROTO_FILE}
  DEPENDS ${PROTO_FILE}
  COMMENT "Generating the OpenSnitch UI protocol"
  VERBATIM)
add_library(snitch_proto STATIC
  ${PROTO_GEN}/ui.pb.cc ${PROTO_GEN}/ui.pb.h
  ${PROTO_GEN}/ui.grpc.pb.cc ${PROTO_GEN}/ui.grpc.pb.h)
target_include_directories(snitch_proto PUBLIC ${PROTO_GEN})
target_link_libraries(snitch_proto PUBLIC gRPC::grpc++ protobuf::libprotobuf)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB snitch_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM snitch_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(snitch_core STATIC ${snitch_sources})
target_include_directories(snitch_core PUBLIC src)
target_link_libraries(snitch_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus
  snitch_proto)
target_compile_options(snitch_core PUBLIC -Wall -Wextra)

add_executable(snitch src/main.cpp src/resources.qrc)
target_link_libraries(snitch PRIVATE snitch_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(snitch_tests tests/snitch_tests.cpp src/resources.qrc)
target_link_libraries(snitch_tests PRIVATE snitch_core Qt6::Test)
add_test(NAME snitch_tests COMMAND snitch_tests)
set_tests_properties(snitch_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS snitch RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/snitch.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/snitch.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/snitch)
