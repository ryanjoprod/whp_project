#include <algorithm>
#include <cmath>

#include "camera_move.h"

namespace whp {
	float zoomForFocus(float currentZoom) {
		return std::max(currentZoom, kFocusMinZoom);
	}

	CameraMove::CameraMove(anim::Vec2 fromOffset, float fromZoom, anim::Vec2 toOffset, float toZoom, float seconds)
		: fromOffset_(fromOffset), toOffset_(toOffset), fromZoom_(fromZoom), toZoom_(toZoom), progress_(0.0f, 1.0f, seconds) {
	}

	void CameraMove::update(float dt) {
		progress_.update(dt);
	}

	void CameraMove::setTarget(anim::Vec2 toOffset, float toZoom) {
		toOffset_ = toOffset;
		toZoom_ = toZoom;
	}

	anim::Vec2 CameraMove::offset() const {
		return anim::lerp(fromOffset_, toOffset_, progress_.value());
	}

	float CameraMove::zoom() const {
		const float t = progress_.value();
		if (t >= 1.0f)
			return toZoom_;  // exactly on the target, not "almost after exp and log
		return std::exp(anim::lerp(std::log(fromZoom_), std::log(toZoom_), t));
	}
}