cmake_minimum_required(VERSION 3.16)
project(ckks_lr LANGUAGES CXX)

find_package(OpenFHE CONFIG REQUIRED)

add_executable(ckks_lr ckks_lr.cpp)
target_compile_features(ckks_lr PRIVATE cxx_std_17)

separate_arguments(openfhe_compile_flags NATIVE_COMMAND "${OpenFHE_CXX_FLAGS}")
target_compile_options(ckks_lr PRIVATE ${openfhe_compile_flags})

target_include_directories(ckks_lr PRIVATE
    ${OPENMP_INCLUDES}
    "${OpenFHE_INCLUDE}"
    "${OpenFHE_INCLUDE}/third-party/include"
    "${OpenFHE_INCLUDE}/core"
    "${OpenFHE_INCLUDE}/pke"
    "${OpenFHE_INCLUDE}/binfhe"
)

target_link_directories(ckks_lr PRIVATE "${OpenFHE_LIBDIR}")
target_link_libraries(ckks_lr PRIVATE ${OpenFHE_SHARED_LIBRARIES})
set_target_properties(ckks_lr PROPERTIES BUILD_RPATH "${OpenFHE_LIBDIR}")