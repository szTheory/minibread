cmake_minimum_required(VERSION 3.25)
project(minibread_libfuturo_consumer C)

# Consume the installed libfuturo package only: no hand-written include or
# library paths. The exported target carries the include directory, the archive
# and its transitive Nesturbator dependency.
find_package(libfuturo 0.4.0 EXACT CONFIG REQUIRED)

add_executable(mb_libfuturo_consumer main.c)
target_link_libraries(mb_libfuturo_consumer PRIVATE libfuturo::libfuturo)
