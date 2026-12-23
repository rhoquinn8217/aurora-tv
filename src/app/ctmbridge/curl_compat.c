/* The app's own libcurl.so.4, for a TV that has none: see curl_compat.cmake.
 *
 * It defines nothing. The curl the app calls is the one its auxiliary filters
 * name, which the dynamic linker loads ahead of this file. The string is only
 * so that the file says what it is (`strings libcurl.so.4`). */
__attribute__((used)) static const char curl_compat_what[] =
        "aurora curl compat: an empty libcurl.so.4 whose auxiliary filters are "
        "/usr/lib/libcurl.so.4 and libcurl.so.5";
