#pragma once

#include <optional>
#include <unordered_map>

#include "animation/easing.h"

namespace anim {
	struct Vec2 {
		float x = 0.0f;
		float y = 0.0f;
		bool operator==(const Vec2&) const = default;
	};

	// Defined in a header, so they need `inline`
	inline float lerp(float a, float b, float t) {
		return a + (b - a) * t;
	}
	inline Vec2 lerp(Vec2 a, Vec2 b, float t) {
		return {
			lerp(a.x, b.x, t), lerp(a.y, b.y, t)
		};
	}

	// One value moving from A to B. Time is passed in (update), never read from a clock.
	template <typename T>
	class Tween {
	public:
		Tween() = default;  // idle: finished, value T{}

		Tween(T from, T to, float seconds, Easing easing = easing::easeInOutCubic)
			: from_(from), to_(to), current_(from), seconds_(seconds), easing_(easing), running_(true) {
			if (seconds_ <= 0.0f)
				finish();
		}

		void update(float dt) {
			if (!running_ || dt <= 0.0f)
				return;
			elapsed_ += dt;
			if (elapsed_ >= seconds_) {
				finish();
				return;
			}
			current_ = lerp(from_, to_, easing_(elapsed_ / seconds_));
		}

		T value() const { return current_; }
		bool finished() const { return !running_; }

		// Continue from where the value is NOW toward a new target: no jump.
		void retarget(T newTo) {
			from_ = current_;
			to_ = newTo;
			elapsed_ = 0.0f;
			running_ = true;
			if (seconds_ <= 0.0f)
				finish();
		}

		// Freeze at the current value
		void cancel() { running_ = false; }

	private:
		void finish() {
			current_ = to_;  // exactly the target, never a rounding of it
			running_ = false;
		}

		T from_{};
		T to_{};
		T current_{};
		float seconds_ = 0.0f;
		float elapsed_ = 0.0f;
		Easing easing_ = easing::easeInOutCubic;
		bool running_ = false;
	};

	// Many values at once (node positions now, panels later). Finished tweens keep their final value
	// until clear(), so the frame that finished still reads the exact target.
	template <typename Key, typename T>
	class TweenGroup {
	public:
		explicit TweenGroup(float seconds = 0.4f, Easing easing = easing::easeInOutCubic)
			: seconds_(seconds), easing_(easing) {}

		void setDuration(float seconds) {
			seconds_ = seconds;  // only tween started afterwards
		}

		// Starts a tween, or when this key is still moving, retargets it (`from` is then ignored).
		void moveTo(const Key& key, T from, T to) {
			auto it = tweens_.find(key);
			if (it != tweens_.end() && !it->second.finished()) {
				it->second.retarget(to);
				return;
			}
			tweens_.insert_or_assign(key, Tween<T>(from, to, seconds_, easing_));
		}

		void update(float dt) {
			for (auto& entry : tweens_)
				entry.second.update(dt);
		}

		std::optional<T> value(const Key& key) const {
			auto it = tweens_.find(key);
			if (it == tweens_.end())
				return std::nullopt;
			return it->second.value();
		}

		bool active() const {
			for (const auto& entry : tweens_)
				if (!entry.second.finished())
					return true;
			return false;
		}

		void clear() {
			tweens_.clear();
		}

	private:
		std::unordered_map<Key, Tween<T>> tweens_;
		float seconds_;
		Easing easing_;
	};
}