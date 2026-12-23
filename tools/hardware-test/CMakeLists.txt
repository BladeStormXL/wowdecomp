# Checks the choices the client makes from the computer it runs on, with the values of other computers:
# "ninja HardwareTest", then "HardwareTest". It exits with the number of checks that failed. "HardwareTest -layout"
# prints the cores and the caches of the computer it runs on, as a check of another layout is written.
add_executable(HardwareTest EXCLUDE_FROM_ALL
    HardwareTest.cpp
    ${CMAKE_SOURCE_DIR}/engine/base/Processor.cpp
)

target_include_directories(HardwareTest
    PRIVATE
        ${CMAKE_SOURCE_DIR}
)

target_compile_features(HardwareTest PRIVATE cxx_std_20)

# JobsTest: the pool of engine/base/Jobs under loops of every size, "ninja JobsTest", then "JobsTest [seconds]". It
# fails when an element is not done once, when a wake-up is lost, or when threads without work keep the processor busy.
# The limits of a small computer come from outside: an affinity or a job object set on it, WOW_JOB_WORKERS.
add_executable(JobsTest EXCLUDE_FROM_ALL
    JobsTest.cpp
    $<TARGET_OBJECTS:WowClientMain>
)

target_include_directories(JobsTest PRIVATE ${CMAKE_SOURCE_DIR})
# The pool stands on the threads and locks of the client, which do not link apart.
target_link_libraries(JobsTest PRIVATE $<TARGET_PROPERTY:WowClientMain,INTERFACE_LINK_LIBRARIES>)
target_compile_features(JobsTest PRIVATE cxx_std_20)
