#pragma once

#include "animation/tween.h"

namespace whp {
	// Go To Person keeps the zoom, unless it is too small to read a name
	constexpr float kFocusMinZoom = 0.8f;
	float zoomForFocus(float currentZoom);

	// A camera glide from one view to another. Time is passing in (update), never read from a clock.
	// The zoom moves in log space, so zooming from 0.5 to 2.0 passes through 1.0 half way and feels even.
	class CameraMove {
	public:
		CameraMove() = default;  // idle: finished
		CameraMove(anim::Vec2 fromOffset, float fromZoom, anim::Vec2 toOffset, float toZoom, float seconds);

		void update(float dt);

		// The target can still be moving (a Grph node is pushed by the physics): the start stays, only the end changes
		void setTarget(anim::Vec2 toOffset, float toZoom);

		anim::Vec2 offset() const;  // the world point at the center of the view
		float zoom() const;
		bool finished() const {
			return progress_.finished();
		}

	private:
		anim::Vec2 fromOffset_;
		anim::Vec2 toOffset_;
		float fromZoom_ = 1.0f;
		float toZoom_ = 1.0f;
		anim::Tween<float> progress_;  // 0 -> 1, eased
	};
}