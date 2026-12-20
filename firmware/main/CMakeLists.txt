include("${CMAKE_CURRENT_LIST_DIR}/../arcana_component.cmake")
idf_component_register(
 SRCS main.cpp DualBoot.cpp ${ARCANA_FIRMWARE_SOURCES}
 INCLUDE_DIRS ${ARCANA_INCLUDE_DIRS}
 REQUIRES ${ARCANA_REQUIRES})
arcana_configure_component()
# This fork runs next to Life Tiles: updates come from the fork's releases, so an
# update keeps the return to the Life Tiles app chooser (upstream builds lack it).
target_compile_definitions(${COMPONENT_LIB} PRIVATE
  ARCANA_FIRMWARE_REPOSITORY="AdiBroesley/arcana-mtg-life-counter")
