idf_component_register(SRCS "src/mapfile.c" "src/map_zoom.c" "src/map_header.c" INCLUDE_DIRS "include" REQUIRES heap)
set_source_files_properties("src/mapfile.c" PROPERTIES COMPILE_OPTIONS "-O2")
