# Only scripts/Get-Streamline.ps1 performs network I/O. A custom root is a
# trusted build input, just like the selected compiler and Windows SDK.
set(IB_STREAMLINE_ROOT "${PROJECT_SOURCE_DIR}/build/sdk/streamline" CACHE PATH
    "Extracted NVIDIA Streamline SDK root (containing include/ and bin/x64/)")
set(IB_STREAMLINE AUTO CACHE STRING "Use NVIDIA Streamline (AUTO, ON or OFF)")
set_property(CACHE IB_STREAMLINE PROPERTY STRINGS AUTO ON OFF)
option(IB_STREAMLINE_MFG "Include the optional DLSS Frame Generation runtime" ON)

string(TOUPPER "${IB_STREAMLINE}" IB_STREAMLINE)
if(IB_STREAMLINE STREQUAL "AUTO")
    if(EXISTS "${IB_STREAMLINE_ROOT}/include/sl.h")
        set(IB_STREAMLINE ON)
    else()
        set(IB_STREAMLINE OFF)
    endif()
elseif(NOT IB_STREAMLINE MATCHES "^(ON|OFF)$")
    message(FATAL_ERROR "IB_STREAMLINE must be AUTO, ON or OFF")
endif()
if(NOT IB_STREAMLINE)
    message(STATUS "NVIDIA Streamline disabled. Native DX12 rendering only.")
    return()
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR CMAKE_CXX_COMPILER_ARCHITECTURE_ID MATCHES "ARM")
    message(FATAL_ERROR "The supplied Streamline package targets Windows x64")
endif()

# Select production binaries explicitly. The development subdirectory has
# different signing, diagnostics and redistribution requirements.
set(_sl_bin "${IB_STREAMLINE_ROOT}/bin/x64")
set(_sl_dlls sl.interposer.dll sl.common.dll sl.pcl.dll sl.reflex.dll sl.dlss.dll nvngx_dlss.dll)
if(IB_STREAMLINE_MFG)
    list(APPEND _sl_dlls sl.dlss_g.dll nvngx_dlssg.dll)
    target_compile_definitions(ImpulseBank PRIVATE IB_STREAMLINE_MFG=1)
endif()
list(TRANSFORM _sl_dlls PREPEND "${_sl_bin}/")
set(_sl_notices
    "${IB_STREAMLINE_ROOT}/license.txt"
    "${IB_STREAMLINE_ROOT}/3rd-party-licenses.md"
    "${_sl_bin}/nvngx_dlss.license.txt"
    "${_sl_bin}/reflex.license.txt")
foreach(_file "${IB_STREAMLINE_ROOT}/include/sl.h" ${_sl_dlls} ${_sl_notices})
    if(NOT EXISTS "${_file}")
        message(FATAL_ERROR "Missing ${_file}. Run scripts/Get-Streamline.ps1, set IB_STREAMLINE_ROOT, or configure -DIB_STREAMLINE=OFF")
    endif()
endforeach()

# A change to the SDK must refresh the executable's expected DLL identity.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_sl_bin}/sl.interposer.dll")
file(SHA256 "${_sl_bin}/sl.interposer.dll" _sl_hash)
target_include_directories(ImpulseBank SYSTEM PRIVATE "${IB_STREAMLINE_ROOT}/include")
# sl_security.h uses the Windows 10 WinTrust signature settings.
target_compile_definitions(ImpulseBank PRIVATE
    _WIN32_WINNT=0x0A00 WINVER=0x0A00
    IB_STREAMLINE=1 IB_SL_INTERPOSER_SHA256="${_sl_hash}")
target_link_libraries(ImpulseBank PRIVATE bcrypt wintrust crypt32)

# Also refresh missing or updated plugins on builds that require no relink.
set(_sl_out "$<TARGET_FILE_DIR:ImpulseBank>")
add_custom_target(streamline_runtime
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${_sl_out}/licenses/streamline"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${_sl_dlls} "${_sl_out}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${_sl_notices} "${_sl_out}/licenses/streamline"
    DEPENDS ${_sl_dlls} ${_sl_notices}
    VERBATIM)
add_dependencies(ImpulseBank streamline_runtime)
install(FILES ${_sl_dlls} DESTINATION .)
install(FILES ${_sl_notices} DESTINATION licenses/streamline)
message(STATUS "NVIDIA Streamline enabled from ${IB_STREAMLINE_ROOT} (MFG support: ${IB_STREAMLINE_MFG})")
