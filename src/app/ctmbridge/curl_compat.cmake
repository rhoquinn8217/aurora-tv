# A libcurl.so.4 of the app's own, for a TV that has no libcurl.so.4.
#
# The app is linked against libcurl.so.4. webOS 4 and older ship curl only as
# libcurl.so.5 (the same library under another name), so there the app does
# not start without help (the C8, webOS 4.4.3). The help used to be commons'
# curl-abi-fix, a libcurl.so.4 that NEEDS libcurl.so.5. Upstream removed it in
# v1.3.1: the C5 (webOS 11) has only libcurl.so.4 and searches the app's lib
# folder before its own, so it took that shim, found no libcurl.so.5, and the
# app did not start.
#
# This one needs nothing. It is an empty library with two optional "auxiliary"
# filters (ld --auxiliary). When it is loaded, the dynamic linker also loads
# /usr/lib/libcurl.so.4 if the TV has it, and libcurl.so.5 if the TV has that,
# and puts what it found AHEAD of this file, so every curl call goes straight
# to the TV's own curl. A filter that is missing is skipped without an error.
# - A TV that finds its own libcurl.so.4 first never loads this file at all.
# - The C5, which finds this one first, gets /usr/lib/libcurl.so.4 through it.
# - webOS 4 gets libcurl.so.5.
# ⚠️ Not the shim upstream's AGENTS.md says not to bring back: that one could
# stop the app from starting, and this one cannot.
# rhoquinn8217, 2026-10-27, on webOS 4 losing the app: "make it conditional".
if (TARGET_WEBOS)
    add_library(curl_compat SHARED ${CMAKE_CURRENT_LIST_DIR}/curl_compat.c)
    # One file, libcurl.so.4, and no libcurl.so link beside it, so that no
    # link of the app's can take this file for the real curl.
    set_target_properties(curl_compat PROPERTIES
            OUTPUT_NAME "curl"
            SUFFIX ".so.4"
            NO_SONAME TRUE)
    # The path is spelt out for libcurl.so.4: that name alone would find this
    # file again.
    target_link_options(curl_compat PRIVATE
            "-Wl,-soname,libcurl.so.4"
            "-Wl,--auxiliary=/usr/lib/libcurl.so.4"
            "-Wl,--auxiliary=libcurl.so.5")
    # lib/ is the folder webOS adds to an app's library path.
    install(TARGETS curl_compat LIBRARY DESTINATION lib)
endif ()
