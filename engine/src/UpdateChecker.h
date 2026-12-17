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

	/// the beta channel (config "update_beta", off by default): the pre-releases
	/// too (update/beta.json), when newer than the release
	constexpr const char* CONFIG_BETA = "update_beta";
	void setBetaChannel(bool enabled);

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
	/// the prompt again (the menu's corner button after "not now")
	void reopenPrompt();

	// --- the in-app update: the release's asset downloaded and installed ---
	enum class Install
	{
		Idle,
		Downloading,
		Installing,   ///< Android: the system installer is open
		Restart,      ///< Windows: the files are replaced once the game quits
		Failed
	};
	/// the latest release has a package for this platform (Android: the .apk,
	/// Windows: blobby-windows-*.zip); elsewhere the release page opens instead
	bool canInstall();
	/// downloads the package in the background and installs it
	void startInstall();
	Install installState();
	/// 0..1, or -1 while the size is unknown
	float installProgress();
}
