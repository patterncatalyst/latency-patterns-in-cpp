# Chapter 12 appendix: inter-VM IPC. Three ways to move a fixed-size parcel
# handoff record between two qemu guests - an ivshmem-plain shared-memory
# SPSC ring, AF_VSOCK, and a virtiofs-shared directory - each timed as a
# round trip on the client's own steady_clock (see CLAUDE.md, "Measurement
# discipline": no cross-machine clock skew). A feasibility spike proved the
# ivshmem path works (two qemu guests sharing an ivshmem-plain device, both
# mmapping its BAR2 and seeing each other's writes) before this harness got
# built around it (see CLAUDE.md, "Run the premise probe before building a
# lane").
#
# One binary, ipc_bench, with the transport and role (client vs. echo
# responder) selected by argv[1] (see src/main.cpp for the full mode list
# and src/ivshmem_region.hpp/shm_ring.hpp for the ring protocol). The
# two-guest run itself (ivshmem/vsock/virtiofs end to end) happens in a
# separate lab this repo does not drive; this target only has to build, and
# its ring logic has to pass tests/shm_ring_test.cpp, including under TSan,
# without ever needing a VM.
add_library(ch12_support
  src/ivshmem_device.cpp
  src/socket_io.cpp
  src/options.cpp
  src/report.cpp)
target_include_directories(ch12_support PUBLIC include)
target_link_libraries(ch12_support PUBLIC measurement_harness)
lgtm_apply_common_options(ch12_support)

add_executable(ipc_bench
  src/main.cpp
  src/ivshmem_client.cpp
  src/ivshmem_echo.cpp
  src/vsock_client.cpp
  src/vsock_echo.cpp
  src/virtiofs_client.cpp
  src/virtiofs_echo.cpp)
target_include_directories(ipc_bench PRIVATE include)
target_link_libraries(ipc_bench PRIVATE measurement_harness ch12_support)
lgtm_apply_common_options(ipc_bench)

# The shipped guest artifact: a fully static ipc_bench for delivery into a
# throwaway lowlat-*-style guest whose Fedora base never ran this repo's
# own `conan install`/toolchain bootstrap, so it has neither a matching
# libc++.so nor a guaranteed-compatible glibc to link against dynamically.
# "Fully" static (unlike examples/10-taming-the-host/cpp/CMakeLists.txt's
# CH10_STATIC_RELEASE, which keeps libc dynamic because ch10's binary still
# needs NSS/name resolution on the host) is safe here specifically because
# ipc_bench never resolves a name or touches NSS in any mode: ivshmem is a
# local PCI BAR, vsock addresses a CID directly, virtiofs is a local mount.
# Mirrors ch10's libc++/libc++abi/libunwind static-archive dance and its
# LINK_GROUP:RESCAN workaround for Conan's spdlog/fmt re-insertion exactly
# (see that file's comments for the full reasoning); the only addition is
# -static itself, which also needs the target's static libc (Fedora:
# glibc-static) for the libstdc++ branch and no extra package at all for
# the libc++ branch (libc++'s own archives already came from this repo's
# pinned toolchain bootstrap). Off by default: it only matters for the one
# binary this chapter ships into a guest, not for ctest or any other lane,
# and this iteration does not attempt to build with it on (see this
# chapter's handback report for what was and was not build-verified).
option(CH12_STATIC_RELEASE
  "Statically link ipc_bench's C++ runtime (libc++/libc++abi/libunwind, or libstdc++/libgcc) for guest delivery; libc/libm stay dynamic, exactly as ch10's CH10_STATIC_RELEASE does (a fully -static link needs glibc-static, which the development host does not carry and CLAUDE.md forbids installing)"
  OFF)
if(CH12_STATIC_RELEASE)
  if(CMAKE_CXX_FLAGS MATCHES "-stdlib=libc\\+\\+")
    get_filename_component(_ch12_llvm_bin_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    get_filename_component(_ch12_llvm_root_dir "${_ch12_llvm_bin_dir}" DIRECTORY)
    file(GLOB _ch12_llvm_runtime_dirs "${_ch12_llvm_root_dir}/lib/*-linux-gnu")
    list(GET _ch12_llvm_runtime_dirs 0 _ch12_llvm_runtime_dir)
    set(CH12_LIBCXX_STATIC "${_ch12_llvm_runtime_dir}/libc++.a")
    set(CH12_LIBCXXABI_STATIC "${_ch12_llvm_runtime_dir}/libc++abi.a")
    set(CH12_LIBUNWIND_STATIC "${_ch12_llvm_runtime_dir}/libunwind.a")
    if(NOT EXISTS "${CH12_LIBCXX_STATIC}" OR NOT EXISTS "${CH12_LIBCXXABI_STATIC}" OR NOT EXISTS "${CH12_LIBUNWIND_STATIC}")
      message(FATAL_ERROR
        "CH12_STATIC_RELEASE with -stdlib=libc++ needs libc++.a/libc++abi.a/libunwind.a "
        "under ${_ch12_llvm_runtime_dir}; re-run scripts/bootstrap-toolchain.sh")
    endif()
    target_link_options(ipc_bench PRIVATE -static-libgcc -nostdlib++)
    function(_ch12_resolve_conan_static_lib out_var interface_target)
      get_target_property(_ch12_ill "${interface_target}" INTERFACE_LINK_LIBRARIES)
      foreach(_ch12_item IN LISTS _ch12_ill)
        if(_ch12_item MATCHES "CONAN_LIB::")
          set("${out_var}" "${_ch12_item}" PARENT_SCOPE)
          return()
        endif()
      endforeach()
      message(FATAL_ERROR
        "CH12_STATIC_RELEASE: could not find the real CONAN_LIB:: target behind "
        "${interface_target}'s INTERFACE_LINK_LIBRARIES (${_ch12_ill}); "
        "Conan's CMakeDeps naming convention may have changed")
    endfunction()
    _ch12_resolve_conan_static_lib(CH12_SPDLOG_STATIC spdlog::spdlog)
    target_link_libraries(ipc_bench PRIVATE
      "$<LINK_GROUP:RESCAN,measurement_harness,ch12_support,${CH12_SPDLOG_STATIC},${CH12_LIBCXX_STATIC},${CH12_LIBCXXABI_STATIC},${CH12_LIBUNWIND_STATIC}>")
  else()
    target_link_options(ipc_bench PRIVATE -static-libgcc -static-libstdc++)
  endif()
endif()

add_subdirectory(tests)
