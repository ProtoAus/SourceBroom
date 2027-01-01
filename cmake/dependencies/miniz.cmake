# miniz's BUILD_EXAMPLES/BUILD_TESTS options already default to off when miniz
# is built as a subproject, so no configuration is needed.
#
# miniz declares cmake_minimum_required(VERSION 3.5), which triggers a
# deprecation warning under CMake 4. Treat it as requesting >= 3.10 to silence it.
set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
set(_tb_miniz_uri "gh:richgel999/miniz#3.1.2")
get_patched_cache_key(_tb_miniz_cache_key "${_tb_miniz_uri}" "patches/miniz-strip-msvc-flags.patch")
CPMAddPackage(
  URI "${_tb_miniz_uri}"
  CUSTOM_CACHE_KEY "${_tb_miniz_cache_key}"
  PATCHES "patches/miniz-strip-msvc-flags.patch"
)
unset(CMAKE_POLICY_VERSION_MINIMUM)

suppress_dependency_warnings(miniz)
apply_sanitizer_options(miniz)
