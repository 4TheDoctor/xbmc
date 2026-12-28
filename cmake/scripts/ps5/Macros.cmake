# Kodi normally builds libdvdnav into a dlopen()-ed wrapper .so under
# system/players/VideoPlayer. A PS5 title cannot load a plain .so, so FindLibDvd
# links the static libraries into the app instead (see DllDvdNav.h). There is no
# access to the console's drive: this plays DVD folders and disc images.
function(core_link_library lib wraplib)
  message(STATUS "PS5: skipping core_link_library(${lib} ${wraplib}) - linked into the app")
endfunction()
