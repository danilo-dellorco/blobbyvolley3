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
	/// No-op if a check is already running, or (force == false) if the last one
	/// is less than RECHECK_MS old.
	void checkAsync(bool force = false);

	/// the automatic check (config "auto_update_check"), on by default
	void setAutoCheck(bool enabled);
	/// checkAsync(false) when the automatic check is on: cheap, call it every frame
	/// (the main menu does, so an app left in the background still finds a new release)
	void autoCheck();

	/// the version the player chose to skip (config "update_skip"): no prompt for it
	constexpr const char* CONFIG_SKIP = "update_skip";
	void setSkippedVersion(const std::string& version);
	/// the main menu's prompt: a newer release, not skipped, not dismissed ("not now")
	bool shouldPrompt();
	/// a newer release that the player did not skip (the menu's corner button)
	bool updateNotSkipped();
	/// "not now": no prompt again until the game restarts
	void dismissPrompt();

	UpdateStatus status();
	std::string latestVersion();
	std::string releaseNotes();

	/// Opens the GitHub Releases page in the system browser.
	void openReleasePage();
}
