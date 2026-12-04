#pragma once

#include <string>

enum class UpdateStatus
{
	Idle,
	Checking,
	UpToDate,
	UpdateAvailable,
	Error
};

/// Asynchronous GitHub Releases update checker (non-blocking, cross-platform).
namespace UpdateChecker
{
	constexpr const char* CONFIG_AUTO = "auto_update_check";
	constexpr const char* RELEASE_URL =
		"https://github.com/danilo-dellorco/blobbyvolley3/releases/latest";

	/// Starts a background HTTPS check against GitHub Releases.
	/// No-op if a check is already running, or if already checked and force == false.
	void checkAsync(bool force = false);

	UpdateStatus status();
	std::string latestVersion();
	std::string releaseNotes();

	/// Opens the GitHub Releases page in the system browser.
	void openReleasePage();
}
