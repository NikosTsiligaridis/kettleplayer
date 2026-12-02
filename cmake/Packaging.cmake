# SPDX-License-Identifier: GPL-3.0-or-later
# .deb packages (CPack), one per Ubuntu release, built against that release's
# own Qt 6 and libmpv:
#   cmake -DKP_PACKAGE_DEB=ON -DKP_DEB_DISTRO=ubuntu24.04 ... && cpack
# Dependencies are computed from the binary by dpkg-shlibdeps.

set(KP_DEB_DISTRO "" CACHE STRING "Distro tag for the .deb file name, e.g. ubuntu24.04")
set(KP_DEB_REVISION "1" CACHE STRING "Debian package revision")

set(CPACK_GENERATOR "DEB")
set(CPACK_PACKAGE_NAME "kettleplayer")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "video player with PotPlayer-style controls")
set(CPACK_PACKAGE_DESCRIPTION "A media player for Linux, heavily inspired by PotPlayer: the same
keyboard shortcuts, a right-click menu that does everything, playlists, A-B
repeat, subtitle sync, subtitle download from OpenSubtitles.com and subtitle
generation from speech with whisper.cpp. Built on libmpv and Qt 6.")
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
set(CPACK_STRIP_FILES ON)
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Nikos Tsiligaridis <34250462+NikosTsiligaridis@users.noreply.github.com>")
set(CPACK_DEBIAN_PACKAGE_SECTION "video")
set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/NikosTsiligaridis/kettleplayer")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
# Qt's Wayland platform plugin is a separate package that shlibdeps can't see.
set(CPACK_DEBIAN_PACKAGE_DEPENDS "qt6-wayland")
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "ffmpeg")
set(CPACK_DEBIAN_PACKAGE_SUGGESTS "whisper.cpp-tools")
set(CPACK_DEBIAN_PACKAGE_RELEASE "${KP_DEB_REVISION}")
if(KP_DEB_DISTRO)
    set(CPACK_DEBIAN_FILE_NAME "kettleplayer_${PROJECT_VERSION}-${KP_DEB_REVISION}_${KP_DEB_DISTRO}_amd64.deb")
else()
    set(CPACK_DEBIAN_FILE_NAME "DEB-DEFAULT")
endif()

# Files Debian policy (lintian) expects in every package.
install(FILES packaging/debian/copyright DESTINATION share/doc/kettleplayer)
set(_kp_changelog "${CMAKE_BINARY_DIR}/changelog.Debian")
string(TIMESTAMP _kp_now "%a, %d %b %Y %H:%M:%S +0000" UTC)
file(WRITE "${_kp_changelog}" "kettleplayer (${PROJECT_VERSION}-${KP_DEB_REVISION}) unstable; urgency=medium

  * Release ${PROJECT_VERSION}.

 -- ${CPACK_DEBIAN_PACKAGE_MAINTAINER}  ${_kp_now}
")
add_custom_command(OUTPUT "${_kp_changelog}.gz"
    COMMAND gzip -9n -c "${_kp_changelog}" > "${_kp_changelog}.gz"
    DEPENDS "${_kp_changelog}")
add_custom_target(kp_deb_changelog ALL DEPENDS "${_kp_changelog}.gz")
install(FILES "${_kp_changelog}.gz" DESTINATION share/doc/kettleplayer)

include(CPack)
