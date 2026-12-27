# The pinned ymfm table merges rates 5 and 7 with 4 and 6. The YM3812
# distinguishes all four (Yamaha YM3812 Application Manual, tables 3-2
# and 3-6). Keep the original clock divider and select the normal 5/8
# and 7/8 step patterns from the next group only at the increment lookup.
#
# Both translation units that include ymfm_fm.ipp must see the same template
# definition. Build private copies so even a shared offline checkout stays
# pristine. Recheck this workaround on an upstream update.
function(chr_add_ymfm src)
    set(out "${CMAKE_CURRENT_BINARY_DIR}/ymfm-opl2")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${src}/ymfm_fm.ipp")
    file(READ "${src}/ymfm_fm.ipp" fm)
    string(FIND "${fm}" "0x10101010, 0x10101010, 0x11101110, 0x11101110," slow_rates)
    string(FIND "${fm}" "0x10101010, 0x10111010, 0x11101110, 0x11111110,  // 8-11" next_rates)
    string(REPLACE "uint32_t increment = attenuation_increment(rate, relevant_bits);"
        [=[const uint32_t pattern = std::is_same_v<RegisterType, opl2_registers> &&
		(rate == 5 || rate == 7) ? rate + 4 : rate;
	uint32_t increment = attenuation_increment(pattern, relevant_bits);]=]
        corrected "${fm}")
    if(slow_rates EQUAL -1 OR next_rates EQUAL -1 OR corrected STREQUAL fm)
        message(FATAL_ERROR "Review the YM3812 slow envelope correction for this ymfm revision")
    endif()

    configure_file("${src}/ymfm_opl.cpp" "${out}/ymfm_opl.cpp" COPYONLY)
    configure_file("${src}/ymfm_pcm.cpp" "${out}/ymfm_pcm.cpp" COPYONLY)
    file(CONFIGURE OUTPUT "${out}/ymfm_fm.ipp" CONTENT [=[#include "ymfm_opl.h"
#include <type_traits>
@corrected@]=] @ONLY)

    add_library(chr_ymfm STATIC
        "${out}/ymfm_opl.cpp"
        "${src}/ymfm_adpcm.cpp"
        "${out}/ymfm_pcm.cpp")
    target_include_directories(chr_ymfm SYSTEM PUBLIC "${src}")
    target_compile_features(chr_ymfm PRIVATE cxx_std_17)
endfunction()
