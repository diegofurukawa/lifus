cmake_minimum_required(VERSION 3.22)
project(lifus LANGUAGES CXX VERSION 1.2.1)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
add_compile_options(-Wall -Wextra)

option(BUILD_PREVIEW "Build lifus-preview, which shows the interface with made up data" OFF)

option(BUILD_TESTS "Build the unit tests" OFF)

find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets Svg DBus Network LinguistTools)
find_package(LibArchive REQUIRED)
find_library(WIM_LIBRARY wim REQUIRED)
find_library(HIVEX_LIBRARY hivex REQUIRED)
find_program(GRUB_MKIMAGE grub-mkimage REQUIRED)
set(GRUB_MODULES /usr/lib/grub/i386-pc CACHE PATH "Folder of the GRUB modules for PCs with BIOS")

add_compile_definitions(LIFUS_VERSION="${PROJECT_VERSION}")
find_package(Threads REQUIRED)

add_library(lifus_core STATIC
	src/core/BootConfig.cpp
	src/core/Checksums.cpp
	src/core/Devices.cpp
	src/core/Format.cpp
	src/core/ImageAnalyzer.cpp
	src/core/ImageStream.cpp
	src/core/Job.cpp
	src/core/LayoutPlan.cpp
	src/core/Md5List.cpp
	src/core/Paths.cpp
	src/core/TimeEstimate.cpp
	src/core/Udf.cpp
	src/core/Unattend.cpp
	src/core/UsedBlocks.cpp)
target_include_directories(lifus_core PUBLIC src)
target_link_libraries(lifus_core PUBLIC Qt6::Core LibArchive::LibArchive Threads::Threads)

# The boot loader for PCs with BIOS becomes part of the helper.
set(GRUB_OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/grub)
add_custom_command(
	OUTPUT ${GRUB_OUTPUT}/core.img ${GRUB_OUTPUT}/core-small.img ${GRUB_OUTPUT}/boot.img
	COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/resources/boot/create-grub.sh ${GRUB_MODULES} ${GRUB_OUTPUT}
	DEPENDS resources/boot/create-grub.sh resources/boot/grub/early.cfg resources/boot/grub/grub.cfg resources/boot/grub/small.cfg)

add_executable(lifus-helper
	src/helper/Boot.cpp
	src/helper/Files.cpp
	src/helper/MediaCheck.cpp
	src/helper/Raw.cpp
	src/helper/Registry.cpp
	src/helper/Reporter.cpp
	src/helper/Runner.cpp
	src/helper/Several.cpp
	src/helper/Stage.cpp
	src/helper/System.cpp
	src/helper/Target.cpp
	src/helper/Windows.cpp
	src/helper/main.cpp
	resources/boot/boot.qrc)
qt_add_resources(lifus-helper grub PREFIX /boot BASE ${GRUB_OUTPUT} FILES ${GRUB_OUTPUT}/core.img ${GRUB_OUTPUT}/core-small.img ${GRUB_OUTPUT}/boot.img)
target_link_libraries(lifus-helper PRIVATE lifus_core ${WIM_LIBRARY} ${HIVEX_LIBRARY})

add_library(lifus_gui STATIC
	src/gui/Backend.cpp
	src/gui/ConfirmDialog.cpp
	src/gui/DeviceCard.cpp
	src/gui/ImageCard.cpp
	src/gui/MainWindow.cpp
	src/gui/OptionsCard.cpp
	src/gui/PartitionMap.cpp
	src/gui/ProgressPage.cpp
	src/gui/ResultPage.cpp
	src/gui/Theme.cpp
	src/gui/Widgets.cpp
	resources/resources.qrc)
target_link_libraries(lifus_gui PUBLIC lifus_core Qt6::Widgets Qt6::Svg Qt6::DBus)

qt_add_translations(lifus_gui
	TS_FILES translations/lifus_pt_BR.ts
	RESOURCE_PREFIX /translations
	LUPDATE_OPTIONS -no-obsolete -locations none)

add_library(lifus_app STATIC
	src/app/App.cpp
	src/app/Dialogs.cpp
	src/app/Messages.cpp
	src/app/WindowsDownload.cpp)
target_link_libraries(lifus_app PUBLIC lifus_gui Qt6::Network)
add_executable(lifus src/app/main.cpp)
target_link_libraries(lifus PRIVATE lifus_app)

if (BUILD_PREVIEW)
	add_executable(lifus-preview tools/preview/main.cpp)
	target_link_libraries(lifus-preview PRIVATE lifus_gui)
endif()

if (BUILD_TESTS)
	enable_testing()
	add_executable(lifus-job tools/job/main.cpp)
	target_link_libraries(lifus-job PRIVATE lifus_core)
	find_package(Qt6 REQUIRED COMPONENTS Test)
	foreach (name devices bootconfig unattend analyzer streams layout usedblocks timeestimate)
		add_executable(test_${name} tests/test_${name}.cpp)
		target_link_libraries(test_${name} PRIVATE lifus_core Qt6::Test)
		target_compile_definitions(test_${name} PRIVATE TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests")
		add_test(NAME ${name} COMMAND test_${name})
	endforeach()
	add_executable(test_download tests/test_download.cpp)
	target_link_libraries(test_download PRIVATE lifus_app Qt6::Test)
	add_test(NAME download COMMAND test_download)
endif()

# The helper is not meant to be started by hand, so it stays out of the search path.
install(TARGETS lifus DESTINATION bin)
install(TARGETS lifus-helper DESTINATION lib/lifus)
install(FILES packaging/lifus.desktop DESTINATION share/applications)
install(FILES resources/lifus.svg DESTINATION share/icons/hicolor/scalable/apps)
install(FILES packaging/io.github.diegofurukawa.lifus.policy DESTINATION share/polkit-1/actions)
install(FILES packaging/io.github.diegofurukawa.lifus.metainfo.xml DESTINATION share/metainfo)
install(FILES packaging/copyright DESTINATION share/doc/lifus)
include(packaging/CPackDeb.cmake)
