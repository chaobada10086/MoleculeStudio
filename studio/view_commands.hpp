#pragma once
#include <algorithm>
#include <string>

namespace studio_view {

constexpr double kMinZoomScale = 0.02;
constexpr double kMaxZoomScale = 80.0;

inline double computeZoomCommandScale(double currentScale, bool actual, int arg) {
    if (actual) return 1.0;
    return std::max(kMinZoomScale, std::min(kMaxZoomScale, currentScale * (arg > 0 ? 1.25 : 0.8)));
}

template <typename SessionType>
inline bool tryExecuteViewCommand(
    SessionType& s, const std::string& op, int arg, std::string& status) {
    if (op == "fit") {
        s.fit();
        return true;
    }
    if (op == "actual" || op == "zoom") {
        auto v = s.view();
        v.scale = computeZoomCommandScale(v.scale, op == "actual", arg);
        s.setView(v);
        return true;
    }
    if (op == "fixedLength") {
        s.dragFixedLength = !s.dragFixedLength;
        status = s.dragFixedLength ? "\u9501\u5b9a\u952e\u957f\uff1a\u5f00" : "\u9501\u5b9a\u952e\u957f\uff1a\u5173";
        return true;
    }
    if (op == "fixedAngles") {
        s.fixedAngle = !s.fixedAngle;
        status = s.fixedAngle ? "\u56fa\u5b9a\u89d2\u5ea6\uff1a\u5f00" : "\u56fa\u5b9a\u89d2\u5ea6\uff1a\u5173";
        return true;
    }
    return false;
}

} // namespace studio_view
