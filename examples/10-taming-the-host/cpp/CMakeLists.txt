# Chapter 10: taming the host. The scan-to-divert hot path, measured in a
# tight loop against a reproducible background noise load, with CPU
# affinity, SCHED_FIFO real-time scheduling, and mlockall memory locking
# applied as runtime-selectable lanes (see CLAUDE.md, "The spine";
# _plans/r06-plan.md). The only VM-lab chapter: every tuning wrapper
# degrades to a labelled "not applied" when run unprivileged on this
# repo's own development host (see CLAUDE.md, "Never change the
# development host") and is expected to actually apply only inside the
# throwaway `lowlat-*` KVM guest a later step in this iteration drives.
add_library(ch10_support
  src/hot_path.cpp
  src/tuning.cpp
  src/noise_load.cpp
  src/jitter_trial.cpp)
target_include_directories(ch10_support PUBLIC include)
target_link_libraries(ch10_support PUBLIC measurement_harness line_simulator Threads::Threads)
lgtm_apply_common_options(ch10_support)

add_executable(ch10_taming_the_host src/main.cpp)
target_include_directories(ch10_taming_the_host PRIVATE include)
target_link_libraries(ch10_taming_the_host PRIVATE
  measurement_harness ch10_support line_simulator Threads::Threads)
lgtm_apply_common_options(ch10_taming_the_host)

# The shipped release artifact runs on a bare Fedora KVM guest provisioned
# from a cloud image with no host Clang/libc++ install (see
# _plans/r06-plan.md, step "Build the release binary (static
# libc++/libc++abi) on the host, ship it into one throwaway guest"). This
# repo's default lanes link the system libstdc++ dynamically (see
# top-level CMakeLists.txt: no -stdlib=libc++ anywhere), so statically
# linking the C++ runtime --- not the whole binary, libc/NSS stays dynamic,
# since a fully static glibc binary breaks name resolution and is the
# specific thing this option avoids --- is the smallest change that makes
# the binary portable to a guest that never ran `conan install` or built
# this repo's toolchain. Off by default: it only matters for the one
# binary this chapter ships into the guest, not for ctest or the other
# three lanes.
#
# Verified invocation (the libc++ branch below; this is what demo.sh should
# use, since the host never has the libstdc++-static package the other
# branch needs -- see CLAUDE.md "Never change the development host"):
#   conan install . -pr:a conan/profiles/clang23 -s compiler.libcxx=libc++ \
#       -s build_type=Release --build=missing -of build-release-static
#   cmake -S . -B build-release-static \
#       -DCMAKE_TOOLCHAIN_FILE=build-release-static/conan_toolchain.cmake \
#       -DCMAKE_BUILD_TYPE=Release -DENABLE_CLANG_TIDY=OFF \
#       -DCMAKE_CXX_FLAGS=-stdlib=libc++ -DCMAKE_EXE_LINKER_FLAGS=-stdlib=libc++ \
#       -DCH10_STATIC_RELEASE=ON
#   cmake --build build-release-static --target ch10_taming_the_host
# The resulting binary lands at
# build-release-static/examples/10-taming-the-host/cpp/ch10_taming_the_host;
# `ldd` on it shows only libm.so.6, libc.so.6, and the dynamic loader.
option(CH10_STATIC_RELEASE
  "Statically link the C++ runtime (libc++/libc++abi/libunwind, or libstdc++/libgcc) into ch10_taming_the_host for guest delivery"
  OFF)
if(CH10_STATIC_RELEASE)
  if(CMAKE_CXX_FLAGS MATCHES "-stdlib=libc\\+\\+")
    # libc++/libc++abi, statically, using the exact archives this repo's own
    # pinned toolchain ships (see _plans/r06-plan.md: "static
    # libc++/libc++abi"; scripts/bootstrap-toolchain.sh): no host package is
    # needed for this branch. clang's default link step always appends a
    # *dynamic* -lc++/-lc++abi/-lunwind near the end of the link line, which
    # a -Wl,-Bstatic bracket placed earlier cannot override (verified: the
    # resulting binary still carried libc++.so.1/libc++abi.so.1/libunwind.so.1
    # as NEEDED). -nostdlib++ suppresses that default entirely, and the
    # three static archives are then named explicitly, in the dependency
    # order libc++abi and libunwind actually need (c++ -> c++abi -> unwind).
    #
    # This branch is only reachable when the whole examples/ tree was
    # configured with -stdlib=libc++ (its own CMAKE_CXX_FLAGS, set globally,
    # not per target): mixing libc++ and libstdc++ objects in one binary is
    # an ABI violation, so this repo's shared build-release tree (which
    # builds every other chapter against the default libstdc++; see
    # top-level CMakeLists.txt) must never turn this option on in place. A
    # dedicated Conan profile with compiler.libcxx=libc++, installed into
    # its own binaryDir and configured with
    # -DCMAKE_CXX_FLAGS=-stdlib=libc++ -DCMAKE_EXE_LINKER_FLAGS=-stdlib=libc++,
    # keeps the whole tree consistent (see examples/10-taming-the-host's
    # README for the exact commands once demo.sh adds them).
    get_filename_component(_ch10_llvm_bin_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    get_filename_component(_ch10_llvm_root_dir "${_ch10_llvm_bin_dir}" DIRECTORY)
    file(GLOB _ch10_llvm_runtime_dirs "${_ch10_llvm_root_dir}/lib/*-linux-gnu")
    list(GET _ch10_llvm_runtime_dirs 0 _ch10_llvm_runtime_dir)
    set(CH10_LIBCXX_STATIC "${_ch10_llvm_runtime_dir}/libc++.a")
    set(CH10_LIBCXXABI_STATIC "${_ch10_llvm_runtime_dir}/libc++abi.a")
    set(CH10_LIBUNWIND_STATIC "${_ch10_llvm_runtime_dir}/libunwind.a")
    if(NOT EXISTS "${CH10_LIBCXX_STATIC}" OR NOT EXISTS "${CH10_LIBCXXABI_STATIC}" OR NOT EXISTS "${CH10_LIBUNWIND_STATIC}")
      message(FATAL_ERROR
        "CH10_STATIC_RELEASE with -stdlib=libc++ needs libc++.a/libc++abi.a/libunwind.a "
        "under ${_ch10_llvm_runtime_dir}; re-run scripts/bootstrap-toolchain.sh")
    endif()
    target_link_options(ch10_taming_the_host PRIVATE -static-libgcc -nostdlib++)
    # The three archives go through target_link_libraries, not
    # target_link_options: CMake's generated link line is
    # "$FLAGS $LINK_FLAGS $in -o $out $LINK_PATH $LINK_LIBRARIES" (verified
    # against this target's own build.ninja rule), so anything in
    # target_link_options lands *before* the object files and every other
    # library, where a static archive cannot resolve anything yet.
    #
    # A plain trailing target_link_libraries() call still is not enough:
    # CMake's own transitive-dependency flattening re-inserts a second copy
    # of measurement_harness (and, right after it, spdlog/fmt) *after*
    # wherever the archives were placed, because ch10_support already links
    # measurement_harness publicly (a diamond CMake resolves by repeating
    # the library, not by moving it earlier) -- verified by inspecting this
    # target's own generated link command. GNU ld only resolves a static
    # archive's symbols against references seen *before* it in a single
    # left-to-right pass, so that reinserted spdlog/fmt landed after
    # libc++.a/libc++abi.a and hundreds of their symbols went unresolved.
    # LINKER:--start-group/--end-group (translated by CMake to
    # -Wl,--start-group/--end-group) makes ld rescan every member of the
    # bracket until no more symbols are needed, independent of CMake's
    # placement choices; restating the ordinary dependencies here is
    # harmless for static archives.
    # A manual "LINKER:--start-group ... --end-group" bracket around plain
    # target names is not enough: CMake's own deduplication recognizes
    # spdlog::spdlog is already scheduled to appear later (via
    # measurement_harness's PUBLIC link) and silently drops the
    # redundant-looking request from inside the bracket, leaving the one
    # real occurrence exactly where it was, after the closing marker
    # (verified: the generated link command never repeated libspdlog.a).
    #
    # $<LINK_GROUP:RESCAN,...> (CMake >= 3.24; this repo requires >= 3.25) is
    # the mechanism actually meant for this, but it refuses to wrap an
    # INTERFACE library at all (CMake emits an author warning and silently
    # drops it from the group): spdlog::spdlog and fmt::fmt are themselves
    # INTERFACE aliases in Conan's CMakeDeps output, each pointing at the
    # real compiled-library target through a config-gated generator
    # expression in INTERFACE_LINK_LIBRARIES (named
    # CONAN_LIB::<pkg>_<component>_<CONFIG>; verified by probing both
    # properties directly). Pulling that real entry out and feeding it to
    # RESCAN instead lets CMake wrap the actual STATIC_LIBRARY target, not
    # the INTERFACE alias sitting in front of it.
    function(_ch10_resolve_conan_static_lib out_var interface_target)
      get_target_property(_ch10_ill "${interface_target}" INTERFACE_LINK_LIBRARIES)
      foreach(_ch10_item IN LISTS _ch10_ill)
        if(_ch10_item MATCHES "CONAN_LIB::")
          set("${out_var}" "${_ch10_item}" PARENT_SCOPE)
          return()
        endif()
      endforeach()
      message(FATAL_ERROR
        "CH10_STATIC_RELEASE: could not find the real CONAN_LIB:: target behind "
        "${interface_target}'s INTERFACE_LINK_LIBRARIES (${_ch10_ill}); "
        "Conan's CMakeDeps naming convention may have changed")
    endfunction()
    _ch10_resolve_conan_static_lib(CH10_SPDLOG_STATIC spdlog::spdlog)

    # fmt::fmt stays out of the group: pulling its real CONAN_LIB:: target
    # in alongside spdlog's created a genuine dependency cycle (Conan wires
    # an internal "spdlog_..._DEPS_TARGET" from spdlog to fmt::fmt, and with
    # fmt's real target also redirected into this group, CMake's own graph
    # check reported group -> DEPS_TARGET -> fmt::fmt -> group). spdlog is
    # the only member that actually needs libc++'s symbols resolved in the
    # same pass; fmt's ordinary placement (after this group, before -lm) was
    # never the problem.
    target_link_libraries(ch10_taming_the_host PRIVATE
      "$<LINK_GROUP:RESCAN,measurement_harness,ch10_support,line_simulator,${CH10_SPDLOG_STATIC},${CH10_LIBCXX_STATIC},${CH10_LIBCXXABI_STATIC},${CH10_LIBUNWIND_STATIC}>")
  else()
    # libstdc++, statically: the repo's default stdlib (see top-level
    # CMakeLists.txt's Conan toolchain, "-stdlib=libstdc++"). Needs the
    # distro's static archive (Fedora: the libstdc++-static package) on
    # whatever host actually links this target; this repo's own toolchain
    # and Conan packages never provide it, so this is the one external
    # prerequisite this branch does not bundle. Prefer the libc++ branch
    # above (CMAKE_CXX_FLAGS containing -stdlib=libc++) when the build host
    # does not have that package installed, since CLAUDE.md's "Never change
    # the development host" rule means this repo never installs it for you.
    target_link_options(ch10_taming_the_host PRIVATE -static-libgcc -static-libstdc++)
  endif()
endif()

add_subdirectory(tests)
