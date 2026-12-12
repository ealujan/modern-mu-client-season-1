# vcpkg's own miniaudio port at 0.11.26, which the manifest's builtin-baseline does not reach (it has 0.11.25): 0.11.26
# fixes the resource manager's crashes and races after a file fails to load (ADR 0037). It also installs the reverb
# node of miniaudio's extras, which vcpkg's port leaves out, in the layout its `#include "../../../miniaudio.h"`
# expects. Keep it while vcpkg's port lacks either.
set(VCPKG_BUILD_TYPE release) # header-only port

vcpkg_from_github(
  OUT_SOURCE_PATH SOURCE_PATH
  REPO mackron/miniaudio
  REF "${VERSION}"
  SHA512 5b5031bc41e57c8f46a3a27c240bc69a7e2e3180d914329c0b73122ad7d678a77dfb5e5018042ef36ccd25bf00151802908dc8166c906edbf739029bf6017c29
  HEAD_REF master
)

file(INSTALL "${SOURCE_PATH}/miniaudio.h" DESTINATION "${CURRENT_PACKAGES_DIR}/include")
file(INSTALL
  "${SOURCE_PATH}/extras/nodes/ma_reverb_node/ma_reverb_node.h"
  "${SOURCE_PATH}/extras/nodes/ma_reverb_node/ma_reverb_node.c"
  "${SOURCE_PATH}/extras/nodes/ma_reverb_node/verblib.h"
  DESTINATION "${CURRENT_PACKAGES_DIR}/include/extras/nodes/ma_reverb_node")

vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
