#pragma once
#ifdef IPAD_MIP_COMPARE
namespace render::gles::mip_probe {
inline bool enabled{};
inline unsigned images{}, bytes{}, filtered{}, errors{};
}
#endif
