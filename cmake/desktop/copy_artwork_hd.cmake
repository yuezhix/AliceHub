# cmake -DSRC=<drawable-nodpi> -DDST=<share/alicehub/artwork-hd> -P copy_artwork_hd.cmake
# Copies the full-size catalog icons (ic_game_<name>.webp -> <name>.webp) the
# desktop front end shows in its library and online pages.
file(REMOVE_RECURSE "${DST}")
file(MAKE_DIRECTORY "${DST}")
file(GLOB _icons "${SRC}/ic_game_*.webp")
foreach(_icon IN LISTS _icons)
  get_filename_component(_name "${_icon}" NAME)
  string(REGEX REPLACE "^ic_game_" "" _name "${_name}")
  configure_file("${_icon}" "${DST}/${_name}" COPYONLY)
endforeach()
