#pragma once

#include <string>

#include <nlohmann/json.hpp>

namespace whp {
	struct AppSettings {
		float repulsionStrength = 8000.0f;
		float springStrength = 0.02f;
		float restLength = 150.0f;
		float damping = 0.85f;
		float centeringStrength = 0.01f;
		int graphStepsPerFrame = 8;  // physics steps per frame: high settles faster, costs more CPU
		float lodZoomThreshold = 0.4f;
		float layoutAnimationSeconds = 0.4f;  // Graph -> Tree slide; 0 = no animation
	};

	std::string serializeAppSettings(const AppSettings& settings);
	AppSettings deserializeAppSettings(const std::string& jsonText);
}
