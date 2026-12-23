# Checks the choices the client makes from the computer it runs on, with the values of other computers:
# "ninja HardwareTest", then "HardwareTest". It exits with the number of checks that failed.
add_executable(HardwareTest EXCLUDE_FROM_ALL
    HardwareTest.cpp
)

target_include_directories(HardwareTest
    PRIVATE
        ${CMAKE_SOURCE_DIR}
)

target_compile_features(HardwareTest PRIVATE cxx_std_20)
