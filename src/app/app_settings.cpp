#include <algorithm>

#include "app_settings.h"
#include "logger.h"

namespace whp {
	std::string serializeAppSettings(const AppSettings& settings) {
		nlohmann::json j;

		j["repulsionStrength"] = settings.repulsionStrength;
		j["springStrength"] = settings.springStrength;
		j["restLength"] = settings.restLength;
		j["damping"] = settings.damping;
		j["centeringStrength"] = settings.centeringStrength;
		j["graphStepsPerFrame"] = settings.graphStepsPerFrame;
		j["lodZoomThreshold"] = settings.lodZoomThreshold;
		j["layoutAnimationSeconds"] = settings.layoutAnimationSeconds;

		return j.dump(2);
	}

	AppSettings deserializeAppSettings(const std::string& jsonText) {
		AppSettings settings;  // defaults, used if parsing fails or fields are missing

		try {
			nlohmann::json j = nlohmann::json::parse(jsonText);

			settings.repulsionStrength = j.value("repulsionStrength", settings.repulsionStrength);
			settings.springStrength = j.value("springStrength", settings.springStrength);
			settings.restLength = j.value("restLength", settings.restLength);
			settings.damping = j.value("damping", settings.damping);
			settings.centeringStrength = j.value("centeringStrength", settings.centeringStrength);
			settings.graphStepsPerFrame = std::clamp(j.value("graphStepsPerFrame", settings.graphStepsPerFrame), 1, 8);
			settings.lodZoomThreshold = j.value("lodZoomThreshold", settings.lodZoomThreshold);
			settings.layoutAnimationSeconds = std::clamp(j.value("layoutAnimationSeconds", settings.layoutAnimationSeconds), 0.0f, 1.0f);
		}
		catch (const std::exception& e) {
			Logger::log(LogLevel::Warning, std::string("Failed to parse app settings, using defaults: ") + e.what());
		}

		return settings;
	}
}
